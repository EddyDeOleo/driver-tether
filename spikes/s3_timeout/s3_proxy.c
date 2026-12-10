/* S3 proxy-like RM: forwards to the hung backend with a TimerTimeout.
 *
 * Usage: s3_proxy [path=/dev/spike/s3proxy] [label=PROXY] [backend=/dev/spike/s3hung]
 * S3_DCMD_FWD: arms TimerTimeout(200ms, SEND|REPLY, SIGEV_UNBLOCK) in the
 *   handler thread, then devctl()s S3_DCMD_HANG on the backend fd.
 *   Expectation: ETIMEDOUT in ~200ms, handler thread released.
 * S3_DCMD_PINGFWD: forwards S3_DCMD_PING with NO timeout (fast-path check).
 * S3_DCMD_IDENT: proxy's own pid+label (16B-header data reply, S2 shape).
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

#include "s3_proto.h"

static const char *g_label = "PROXY";
static int g_befd = -1;
static int g_rawcoid = -1;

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

static int io_devctl(resmgr_context_t *ctp, io_devctl_t *msg,
                     RESMGR_OCB_T *ocb)
{
    (void)ocb;
    if (msg->i.dcmd == S3_DCMD_FWD) {
        struct sigevent ev;
        _Uint64t ntime;
        int rc;
        memset(&ev, 0, sizeof(ev));
        ev.sigev_notify = SIGEV_UNBLOCK;
        int ttrc;
        ntime = (unsigned long long)S3_FWD_TIMEOUT_MS * 1000000ULL;
        /* NOTE: nonzero rc (timer was pending) is benign: the fresh 200ms
         * arm still applies (proven in raw test). Log and proceed. */
        ttrc = TimerTimeout(CLOCK_MONOTONIC,
                            _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, &ev,
                            &ntime, NULL);
        if (ttrc != 0) {
            fprintf(stderr, "proxy: TimerTimeout rc=%d (proceeding)\n", ttrc);
        }
        rc = devctl(g_befd, S3_DCMD_HANG, NULL, 0, NULL);
        if (rc != 0) {
            return errno; /* expect ETIMEDOUT */
        }
        return EOK; /* backend answered (unexpected) */
    }
    if (msg->i.dcmd == S3_DCMD_FWD2) {
        /* BISECT: same forward but via RAW MsgSend on the open() fd
         * (fds are connections) instead of libc devctl(). */
        struct _io_devctl req;
        char rep[64];
        struct sigevent ev;
        _Uint64t ntime;
        long rc;
        memset(&ev, 0, sizeof(ev));
        ev.sigev_notify = SIGEV_UNBLOCK;
        ntime = (unsigned long long)S3_FWD_TIMEOUT_MS * 1000000ULL;
        TimerTimeout(CLOCK_MONOTONIC,
                     _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, &ev, &ntime,
                     NULL);
        memset(&req, 0, sizeof(req));
        req.type = _IO_DEVCTL;
        req.combine_len = 0;
        req.dcmd = S3_DCMD_HANG;
        req.nbytes = 0;
        req.zero = 0;
        rc = MsgSend(g_befd, &req, sizeof(req), rep, sizeof(rep));
        fprintf(stderr, "proxy: FWD2 raw MsgSend rc=%ld errno=%d(%s)\n", rc,
                errno, strerror(errno));
        if (rc == -1) {
            return errno; /* expect ETIMEDOUT */
        }
        return EOK;
    }
    if (msg->i.dcmd == S3_DCMD_FWD3) {
        /* T1 BISECT: timeout + raw MsgSend to the RAW hung channel
         * (not the RM) from inside the handler. */
        unsigned char smsg[8], rmsg[8];
        struct sigevent ev;
        _Uint64t ntime;
        long rc;
        if (g_rawcoid < 0) {
            return ENXIO;
        }
        memset(&ev, 0, sizeof(ev));
        ev.sigev_notify = SIGEV_UNBLOCK;
        ntime = (unsigned long long)S3_FWD_TIMEOUT_MS * 1000000ULL;
        TimerTimeout(CLOCK_MONOTONIC,
                     _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, &ev, &ntime,
                     NULL);
        memset(smsg, 0xF3, sizeof(smsg));
        rc = MsgSend(g_rawcoid, smsg, sizeof(smsg), rmsg, sizeof(rmsg));
        fprintf(stderr, "proxy: FWD3 raw MsgSend rc=%ld errno=%d(%s)\n", rc,
                errno, strerror(errno));
        if (rc == -1) {
            return errno; /* T0 predicts: never reached (hangs) */
        }
        return EOK;
    }
    if (msg->i.dcmd == S3_DCMD_PINGFWD) {
        int rc = devctl(g_befd, S3_DCMD_PING, NULL, 0, NULL);
        return rc == 0 ? EOK : errno;
    }
    if (msg->i.dcmd == S3_DCMD_IDENT) {
        static struct {
            struct _io_devctl_reply hdr;
            s3_ident_t ident;
        } rep;
        rep.hdr.zero = 0;
        rep.hdr.ret_val = 0;
        rep.hdr.nbytes = sizeof(rep.ident);
        rep.hdr.zero2 = 0;
        rep.ident.pid = getpid();
        if (snprintf(rep.ident.label, sizeof(rep.ident.label), "%s",
                     g_label) < 0) {
            return EIO;
        }
        return _RESMGR_PTR(ctp, &rep, sizeof(rep));
    }
    return iofunc_devctl_default(ctp, msg, ocb);
}

int main(int argc, char *argv[])
{
    const char *path = "/dev/spike/s3proxy";
    const char *backend = "/dev/spike/s3hung";
    dispatch_t *dpp;
    resmgr_attr_t rattr;
    resmgr_connect_funcs_t connect_funcs;
    resmgr_io_funcs_t io_funcs;
    iofunc_attr_t attr;
    resmgr_context_t *ctp;
    int id;

    if (argc > 1) {
        path = argv[1];
    }
    if (argc > 2) {
        g_label = argv[2];
    }
    if (argc > 3) {
        backend = argv[3];
    }
    g_befd = open(backend, O_RDWR);
    if (g_befd < 0) {
        fprintf(stderr, "proxy: open(%s) failed: %s\n", backend,
                strerror(errno));
        return 1;
    }
    { /* T1: also connect to the raw hung channel if its info exists. */
        FILE *info = fopen("/tmp/s3hung.info", "r");
        if (info != NULL) {
            int pid, chid;
            if (fscanf(info, "%d %d", &pid, &chid) == 2) {
                g_rawcoid =
                    ConnectAttach(ND_LOCAL_NODE, pid, chid, 0, 0);
            }
            fclose(info);
        }
        fprintf(stderr, "proxy: rawcoid=%d\n", g_rawcoid);
    }
    dpp = dispatch_create();
    if (dpp == NULL) {
        fprintf(stderr, "proxy: dispatch_create failed: %s\n",
                strerror(errno));
        return 1;
    }
    memset(&rattr, 0, sizeof(rattr));
    rattr.nparts_max = 8;
    rattr.msg_max_size = 2048;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs,
                     _RESMGR_IO_NFUNCS, &io_funcs);
    connect_funcs.open = io_open;
    io_funcs.devctl = io_devctl;
    iofunc_attr_init(&attr, S_IFCHR | 0666, NULL, NULL);
    id = resmgr_attach(dpp, &rattr, path, _FTYPE_ANY, 0, &connect_funcs,
                       &io_funcs, &attr);
    if (id == -1) {
        fprintf(stderr, "proxy: resmgr_attach(%s) failed: %s\n", path,
                strerror(errno));
        return 1;
    }
    printf("READY pid=%d path=%s backend=%s befd=%d id=%d\n", (int)getpid(),
           path, backend, g_befd, id);
    fflush(stdout);
    ctp = resmgr_context_alloc(dpp);
    while ((ctp = resmgr_block(ctp)) != NULL) {
        resmgr_handler(ctp);
    }
    fprintf(stderr, "proxy: resmgr_block failed: %s\n", strerror(errno));
    return 1;
}
