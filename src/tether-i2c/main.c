/* tether-i2c: I2C driver supervisor proxy.
 *
 * Registers the public node with _RESMGR_FLAG_BEFORE and forwards
 * DCMD_I2C_SEND / DCMD_I2C_SENDRECV to the backend's private path.
 * Design: fixed thread pool, in-flight watchdog (per-attempt deadline
 * A), supervisor thread (spawn/respawn/re-init on ESRCH or watchdog
 * trigger; no waitpid, see sup.c), incident log, clean SIGTERM shutdown.
 * Replay policy: idempotent reads (SENDRECV only) are re-forwarded once
 * within D; writes are never replayed.
 *
 * RM skeleton: spikes/s2_rm (verified); 16B devctl reply header: Day 1 §4
 * as refined by the A1 diagnosis (see reply_i2c).
 */
#include <devctl.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <sys/iofunc.h>
#define THREAD_POOL_PARAM_T resmgr_context_t
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <sys/resmgr.h>
#include <hw/i2c.h>

#include "tether.h"

static tether_cfg_t g_cfg;
static tether_rt_t g_rt;

/* _io_devctl request header is 16 bytes; reply reuses the message buffer. */
typedef char check_io_devctl[sizeof(struct _io_devctl) == 16 ? 1 : -1];

static void usage(const char *prog)
{
    printf("usage: %s --backend-path <path> [options]\n", prog);
    printf("  --public <path>        public node (default /dev/i2c0)\n");
    printf("  --backend-u <N>        private backend device number /dev/i2cN (default 1)\n");
    printf("  --backend-path <path>  backend-i2c binary to spawn (required)\n");
    printf("  --attempt-ms A         per-attempt deadline ms (default 100)\n");
    printf("  --deadline-ms D        total per-call budget ms (default 500)\n");
    printf("  --policy failfast|replay  behavior during recovery (default failfast)\n");
    printf("  --log <file>           incident log file (truncated at startup)\n");
    printf("  --init <spec>          reinit list after respawn, e.g. \"0x10=0xAA,17=255\"\n");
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
    if (g_cfg.backend_path == NULL) {
        fprintf(stderr, "tether-i2c: --backend-path is required\n");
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

static int err_for_slot(int slot)
{
    /* -1 stopping, -2 not healthy, -3 table full (cannot happen: the
     * table is far larger than the pool, but stay total). */
    return slot == -2 ? TE_RECOVERING : TE_FAILED;
}

/* Per-call backend open (no shared fd: respawns never invalidate us).
 * Returns the fd, or a negative errno. An open can block against a hung
 * backend; the attempt's slot covers it, so the watchdog still bounds it.
 */
static int attempt_open(tether_rt_t *rt)
{
    int fd = open(rt->bepath, O_RDWR);

    if (fd >= 0) {
        return fd;
    }
    /* Backend gone (respawn gap or unnoticed death): trigger recovery
     * once, fail this attempt fast. */
    return sup_note_backend_gone(rt) == ST_HEALTHY ? -TE_TIMEOUT :
           -TE_RECOVERING;
}

static int io_devctl(resmgr_context_t *ctp, io_devctl_t *msg,
                     RESMGR_OCB_T *ocb)
{
    unsigned char *data = (unsigned char *)msg + sizeof(struct _io_devctl);
    size_t nbytes = msg->i.nbytes;
    int rc;

    (void)ocb;
    /* Replay policy (SENDRECV only): an idempotent read that fails
     * with TE_TIMEOUT or TE_RECOVERING waits for HEALTHY within the
     * total budget D and is re-forwarded ONCE. WRITEs are never replayed.
     * Backend-caused failures only: EINVAL is never retried. */
    if (msg->i.dcmd == DCMD_I2C_SEND) {
        /* Save/restore: the backend's in-place reply must not leak into
         * the echoed request header (see A1 diagnosis). */
        unsigned char hdr[sizeof(i2c_send_t)];
        int slot, befd;
        if (nbytes < sizeof(hdr) || nbytes > TETHER_MAX_NBYTES) {
            return EINVAL;
        }
        slot = slot_acquire(&g_rt, msg->i.dcmd);
        if (slot < 0) {
            return err_for_slot(slot);
        }
        memcpy(hdr, data, sizeof(hdr));
        befd = attempt_open(&g_rt);
        if (befd < 0) {
            slot_release(&g_rt, slot);
            return -befd;
        }
        rc = fwd_send(befd, data, nbytes);
        close(befd);
        slot_release(&g_rt, slot);
        if (rc == ESRCH) {
            sup_note_backend_gone(&g_rt);
            return TE_TIMEOUT;
        }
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
        long long t0 = tether_now_ns();
        int attempt;
        if (nbytes < sizeof(hdr) || nbytes > TETHER_MAX_NBYTES) {
            return EINVAL;
        }
        memcpy(hdr, data, sizeof(hdr));
        rlen = ((const i2c_sendrecv_t *)hdr)->recv_len;
        rc = TE_TIMEOUT;
        for (attempt = 0; attempt < 2; attempt++) {
            int slot = slot_acquire(&g_rt, msg->i.dcmd);
            if (slot < 0) {
                rc = err_for_slot(slot);
            } else {
                int befd = attempt_open(&g_rt);
                if (befd < 0) {
                    rc = -befd;
                } else {
                    rc = fwd_sendrecv(befd, data, nbytes);
                    close(befd);
                    if (rc == ESRCH) {
                        sup_note_backend_gone(&g_rt);
                        rc = TE_TIMEOUT;
                    }
                }
                slot_release(&g_rt, slot);
            }
            if (rc == EOK) {
                break;
            }
            if (attempt == 0 && g_cfg.policy == POLICY_REPLAY &&
                (rc == TE_TIMEOUT || rc == TE_RECOVERING)) {
                /* The slot is released (no watchdog pressure during the
                 * policy wait); restore the request header before the
                 * second attempt and bound the wait by the budget D. */
                long long dl_ns = t0 + g_cfg.deadline_ms * 1000000LL;
                struct timespec dl;
                int healthy;
                memcpy(data, hdr, sizeof(hdr));
                dl.tv_sec = (time_t)(dl_ns / 1000000000LL);
                dl.tv_nsec = (long)(dl_ns % 1000000000LL);
                pthread_mutex_lock(&g_rt.mtx);
                while (g_rt.state != ST_HEALTHY && !g_rt.stop &&
                       tether_now_ns() < dl_ns) {
                    pthread_cond_timedwait(&g_rt.cond, &g_rt.mtx, &dl);
                }
                healthy = (g_rt.state == ST_HEALTHY && !g_rt.stop);
                pthread_mutex_unlock(&g_rt.mtx);
                if (!healthy) {
                    rc = TE_TIMEOUT;
                    break;
                }
                continue;
            }
            break;
        }
        if (rc != EOK) {
            return rc;
        }
        memcpy(data, hdr, sizeof(hdr));
        return reply_i2c(ctp, data, rlen, sizeof(hdr) + rlen);
    }
    return iofunc_devctl_default(ctp, msg, ocb);
}

/* Exact-signature wrappers for the pool slots (S5 pattern). */
static resmgr_context_t *pool_block(resmgr_context_t *ctp)
{
    return resmgr_block(ctp);
}

static int pool_handler(resmgr_context_t *ctp)
{
    return resmgr_handler(ctp);
}

static resmgr_context_t *pool_alloc(dispatch_t *dpp)
{
    return resmgr_context_alloc(dpp);
}

static void pool_free(resmgr_context_t *ctp)
{
    resmgr_context_free(ctp);
}

int main(int argc, char *argv[])
{
    dispatch_t *dpp;
    resmgr_attr_t rattr;
    resmgr_connect_funcs_t connect_funcs;
    resmgr_io_funcs_t io_funcs;
    iofunc_attr_t attr;
    thread_pool_attr_t pool_attr;
    thread_pool_t *pool;
    sigset_t sigs;
    int id, sig = 0;

    if (parse_args(argc, argv) != 0) {
        return 2;
    }
    /* Block SIGTERM/SIGINT everywhere; main collects them via sigwait. */
    sigemptyset(&sigs);
    sigaddset(&sigs, SIGTERM);
    sigaddset(&sigs, SIGINT);
    pthread_sigmask(SIG_BLOCK, &sigs, NULL);
    if (sup_init(&g_rt, &g_cfg) != 0) {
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
    memset(&pool_attr, 0, sizeof(pool_attr));
    pool_attr.handle = dpp;
    pool_attr.block_func = pool_block;
    pool_attr.unblock_func = resmgr_unblock;
    pool_attr.handler_func = pool_handler;
    pool_attr.context_alloc = pool_alloc;
    pool_attr.context_free = pool_free;
    pool_attr.lo_water = TETHER_POOL_SIZE;
    pool_attr.hi_water = TETHER_POOL_SIZE;
    pool_attr.maximum = TETHER_POOL_SIZE;
    pool_attr.increment = 1;
    pool = thread_pool_create(&pool_attr, 0);
    if (pool == NULL) {
        fprintf(stderr, "tether-i2c: thread_pool_create failed: %s\n",
                strerror(errno));
        return 1;
    }
    if (sup_start(&g_rt) != 0) {
        fprintf(stderr, "tether-i2c: supervisor start failed: %s\n",
                strerror(errno));
        return 1;
    }
    if (thread_pool_start(pool) != 0) {
        fprintf(stderr, "tether-i2c: thread_pool_start failed: %s\n",
                strerror(errno));
        return 1;
    }
    printf("READY pid=%d public=%s backend=%s A=%ldms D=%ldms policy=%s "
           "pool=%d\n", (int)getpid(), g_cfg.public_path, g_rt.bepath,
           g_cfg.attempt_ms, g_cfg.deadline_ms,
           g_cfg.policy == POLICY_REPLAY ? "replay" : "failfast",
           TETHER_POOL_SIZE);
    fflush(stdout);
    sigwait(&sigs, &sig);
    printf("tether: caught signal %d, shutting down\n", sig);
    fflush(stdout);
    sup_stop(&g_rt);
    resmgr_detach(dpp, id, _RESMGR_DETACH_ALL);
    thread_pool_destroy(pool);
    dispatch_destroy(dpp);
    return 0;
}
