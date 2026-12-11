/* tether-i2c: I2C driver supervisor proxy (M1: forwarding core).
 *
 * Registers the public node with _RESMGR_FLAG_BEFORE and forwards
 * DCMD_I2C_SEND / DCMD_I2C_SENDRECV to the backend's private path.
 * M1 scope: the backend must already run (started by the caller);
 * watchdog/supervisor/recovery arrive in M3 (see TODO markers).
 *
 * RM skeleton: spikes/s2_rm (verified); 16B devctl reply header: Day 1 §4.
 */
#include <devctl.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <hw/i2c.h>

#include "tether.h"

static tether_cfg_t g_cfg;
static int g_befd = -1;

/* _io_devctl request header is 16 bytes; reply reuses the message buffer. */
typedef char check_io_devctl[sizeof(struct _io_devctl) == 16 ? 1 : -1];

static void usage(const char *prog)
{
    printf("usage: %s [options]\n", prog);
    printf("  --public <path>        public node (default /dev/i2c0)\n");
    printf("  --backend-u <N>        private backend device number /dev/i2cN (default 1)\n");
    printf("  --backend-path <path>  backend-i2c binary for spawn (M3; M1: backend must run)\n");
    printf("  --attempt-ms A         per-attempt deadline ms (default 100; enforced in M3)\n");
    printf("  --deadline-ms D        total per-call budget ms (default 500; enforced in M3)\n");
    printf("  --policy failfast|replay  behavior during recovery (default failfast; M4)\n");
    printf("  --log <file>           incident log file (M3)\n");
    printf("  --init <spec>          reinit transaction list after respawn (M3)\n");
    printf("  --help                 this text\n");
}

static int parse_args(int argc, char *argv[])
{
    int i;

    g_cfg.public_path = "/dev/i2c0";
    g_cfg.backend_u = 1;
    g_cfg.backend_path = NULL;
    g_cfg.attempt_ms = 100;
    g_cfg.deadline_ms = 500;
    g_cfg.policy = POLICY_FAILFAST;
    g_cfg.log_path = NULL;
    g_cfg.init_spec = NULL;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0) {
            usage(argv[0]);
            exit(0);
        } else if (strcmp(argv[i], "--public") == 0 && i + 1 < argc) {
            g_cfg.public_path = argv[++i];
        } else if (strcmp(argv[i], "--backend-u") == 0 && i + 1 < argc) {
            g_cfg.backend_u = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--backend-path") == 0 && i + 1 < argc) {
            g_cfg.backend_path = argv[++i];
        } else if (strcmp(argv[i], "--attempt-ms") == 0 && i + 1 < argc) {
            g_cfg.attempt_ms = atol(argv[++i]);
        } else if (strcmp(argv[i], "--deadline-ms") == 0 && i + 1 < argc) {
            g_cfg.deadline_ms = atol(argv[++i]);
        } else if (strcmp(argv[i], "--policy") == 0 && i + 1 < argc) {
            i++;
            if (strcmp(argv[i], "failfast") == 0) {
                g_cfg.policy = POLICY_FAILFAST;
            } else if (strcmp(argv[i], "replay") == 0) {
                g_cfg.policy = POLICY_REPLAY;
            } else {
                fprintf(stderr, "tether-i2c: bad --policy '%s'\n", argv[i]);
                return -1;
            }
        } else if (strcmp(argv[i], "--log") == 0 && i + 1 < argc) {
            g_cfg.log_path = argv[++i];
        } else if (strcmp(argv[i], "--init") == 0 && i + 1 < argc) {
            g_cfg.init_spec = argv[++i];
        } else {
            fprintf(stderr, "tether-i2c: bad argument '%s'\n", argv[i]);
            return -1;
        }
    }
    if (g_cfg.backend_u < 0 || g_cfg.backend_u > 31 ||
        g_cfg.attempt_ms < 1 || g_cfg.deadline_ms < 1 ||
        g_cfg.attempt_ms > g_cfg.deadline_ms) {
        fprintf(stderr, "tether-i2c: bad values (u 0..31, 1 <= A <= D)\n");
        return -1;
    }
    return 0;
}

static int io_open(resmgr_context_t *ctp, io_open_t *msg,
                   RESMGR_HANDLE_T *handle, void *extra)
{
    iofunc_ocb_t *ocb;
    ocb = iofunc_ocb_calloc(ctp, (iofunc_attr_t *)handle);
    if (ocb == NULL) {
        return ENOMEM;
    }
    return iofunc_open_default(ctp, msg, (iofunc_attr_t *)handle, extra);
}

/* Reply shape: raw MsgReplyv, TWO parts [16B reply header][data] - exact
 * mimicry of the libi2c-master framework (measured with devctlv rparts=1/2
 * probes: the framework's reply arrives as [16B][N], the first 16B being
 * consumed by libc as the reply header). Header is (0, N, N, 0) with
 * N = recv_len (SENDRECV) or len (SEND): ret_val surfaces as the client's
 * dev_info_ptr (isendrecv prints that many bytes), nbytes satisfies
 * libc's validation (else "Message hdr is corrupted!"). Part 1 is the
 * buffer echo (SENDRECV: 20+recv_len bytes, tx tail truncated as the
 * framework does; SEND: nbytes bytes).
 * The resmgr _RESMGR_PTR/_RESMGR_NPARTS path can NOT send this: the
 * framework consumes iov[0] and delivers only iov[1..] (measured: our
 * two-part reply arrived without its first 16B, yielding "Message hdr is
 * corrupted!" client-side).
 * MsgReplyv is synchronous (copies before return), so the stack header
 * and the ctp buffer (owned by this thread) are safe. */
static int reply_i2c(resmgr_context_t *ctp, void *data, size_t hdr_nbytes,
                     size_t data_len)
{
    struct iovec iov[2];
    struct _io_devctl_reply hdr;
    hdr.zero = 0;
    hdr.ret_val = (int)hdr_nbytes; /* surfaces as dev_info_ptr */
    hdr.nbytes = (unsigned)hdr_nbytes;
    hdr.zero2 = 0;
    SETIOV(iov + 0, &hdr, sizeof(hdr));
    SETIOV(iov + 1, data, data_len);
    MsgReplyv(ctp->rcvid, EOK, iov, 2);
    return _RESMGR_NOREPLY;
}

static int io_devctl(resmgr_context_t *ctp, io_devctl_t *msg,
                     RESMGR_OCB_T *ocb)
{
    unsigned char *data = (unsigned char *)msg + sizeof(struct _io_devctl);
    size_t nbytes = msg->i.nbytes;
    int rc;

    (void)ocb;
    /* TODO(M3): state check (RECOVERING -> policy), in-flight watch. */
    if (msg->i.dcmd == DCMD_I2C_SEND) {
        /* Save/restore: the backend's in-place reply clobbers the
         * request header (len reads back 0); the framework echoes it
         * intact and libc validates the echo ("Message hdr is
         * corrupted!" + dev_info_ptr=fmt otherwise). */
        unsigned char hdr[sizeof(i2c_send_t)];
        if (nbytes < sizeof(hdr)) {
            return EINVAL;
        }
        memcpy(hdr, data, sizeof(hdr));
        rc = fwd_send(g_befd, data, nbytes);
        if (rc != 0) {
            return rc;
        }
        memcpy(data, hdr, sizeof(hdr));
        return reply_i2c(ctp, data,
                         ((const i2c_send_t *)hdr)->len, nbytes);
    }
    if (msg->i.dcmd == DCMD_I2C_SENDRECV) {
        unsigned char hdr[sizeof(i2c_sendrecv_t)];
        size_t rlen;
        if (nbytes < sizeof(hdr)) {
            return EINVAL;
        }
        memcpy(hdr, data, sizeof(hdr));
        rlen = ((const i2c_sendrecv_t *)hdr)->recv_len;
        rc = fwd_sendrecv(g_befd, data, nbytes);
        if (rc != 0) {
            return rc;
        }
        memcpy(data, hdr, sizeof(hdr));
        return reply_i2c(ctp, data, rlen, sizeof(hdr) + rlen);
    }
    return iofunc_devctl_default(ctp, msg, ocb);
}

int main(int argc, char *argv[])
{
    char bepath[64];
    dispatch_t *dpp;
    resmgr_attr_t rattr;
    resmgr_connect_funcs_t connect_funcs;
    resmgr_io_funcs_t io_funcs;
    iofunc_attr_t attr;
    resmgr_context_t *ctp;
    int id;

    if (parse_args(argc, argv) != 0) {
        return 2;
    }
    snprintf(bepath, sizeof(bepath), "/dev/i2c%d", g_cfg.backend_u);
    /* TODO(M3): spawn backend from g_cfg.backend_path when missing. */
    g_befd = open(bepath, O_RDWR);
    if (g_befd < 0) {
        fprintf(stderr, "tether-i2c: open(%s) failed: %s (M1: start backend first)\n",
                bepath, strerror(errno));
        return 1;
    }
    dpp = dispatch_create();
    if (dpp == NULL) {
        fprintf(stderr, "tether-i2c: dispatch_create failed: %s\n",
                strerror(errno));
        return 1;
    }
    memset(&rattr, 0, sizeof(rattr));
    rattr.nparts_max = 8;
    rattr.msg_max_size = TETHER_RCV_SIZE;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs,
                     _RESMGR_IO_NFUNCS, &io_funcs);
    connect_funcs.open = io_open;
    io_funcs.devctl = io_devctl;
    iofunc_attr_init(&attr, S_IFCHR | 0666, NULL, NULL);
    id = resmgr_attach(dpp, &rattr, g_cfg.public_path, _FTYPE_ANY,
                       _RESMGR_FLAG_BEFORE, &connect_funcs, &io_funcs, &attr);
    if (id == -1) {
        fprintf(stderr, "tether-i2c: resmgr_attach(%s) failed: %s\n",
                g_cfg.public_path, strerror(errno));
        return 1;
    }
    printf("READY pid=%d public=%s backend=%s A=%ldms D=%ldms policy=%s\n",
           (int)getpid(), g_cfg.public_path, bepath, g_cfg.attempt_ms,
           g_cfg.deadline_ms,
           g_cfg.policy == POLICY_REPLAY ? "replay" : "failfast");
    fflush(stdout);
    /* TODO(M3): fixed thread pool (S5 wiring) + watchdog + supervisor. */
    ctp = resmgr_context_alloc(dpp);
    while ((ctp = resmgr_block(ctp)) != NULL) {
        resmgr_handler(ctp);
    }
    fprintf(stderr, "tether-i2c: resmgr_block failed: %s\n", strerror(errno));
    return 1;
}
