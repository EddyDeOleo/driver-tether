/* Codelab step 1: minimal resource manager.
 *
 * Usage: mini_rm [path=/dev/codelab/mini] [label=UNLABELED]
 *            [flags=none|before|after]
 * Serves open/close via iofunc defaults and one IDENT devctl answering
 * with its own PID + label. Prints READY on successful attach.
 *
 * API grounding (QNX SDP 8.0 headers): dispatch_create, resmgr_attach,
 * resmgr_block/handler (sys/dispatch.h); iofunc_* defaults
 * (sys/iofunc.h); _RESMGR_FLAG_BEFORE (sys/resmgr.h:222).
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>

#include "mini_proto.h"

static const char *g_label = "UNLABELED";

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
    /* Reply = [16B _io_devctl_reply][payload]. Static: _RESMGR_PTR
     * data must outlive the handler return. */
    static struct {
        struct _io_devctl_reply hdr;
        mini_ident_t ident;
    } rep;
    int n;

    (void)ocb;
    if (msg->i.dcmd != MINI_DCMD_IDENT) {
        return iofunc_devctl_default(ctp, msg, ocb);
    }
    rep.hdr.zero = 0;
    rep.hdr.ret_val = 0;
    rep.hdr.nbytes = sizeof(rep.ident);
    rep.hdr.zero2 = 0;
    rep.ident.pid = getpid();
    n = snprintf(rep.ident.label, sizeof(rep.ident.label), "%s", g_label);
    if (n < 0) {
        return EIO;
    }
    return _RESMGR_PTR(ctp, &rep, sizeof(rep));
}

int main(int argc, char *argv[])
{
    const char *path = "/dev/codelab/mini";
    const char *flagstr = "none";
    unsigned flags = 0;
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
        flagstr = argv[3];
    }
    if (strcmp(flagstr, "none") == 0) {
        flags = 0;
    } else if (strcmp(flagstr, "before") == 0) {
        flags = _RESMGR_FLAG_BEFORE;
    } else if (strcmp(flagstr, "after") == 0) {
        flags = _RESMGR_FLAG_AFTER;
    } else {
        fprintf(stderr, "mini_rm: bad flags '%s' (none|before|after)\n",
                flagstr);
        return 2;
    }
    dpp = dispatch_create();
    if (dpp == NULL) {
        fprintf(stderr, "mini_rm: dispatch_create failed: %s\n",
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
    id = resmgr_attach(dpp, &rattr, path, _FTYPE_ANY, flags, &connect_funcs,
                       &io_funcs, &attr);
    if (id == -1) {
        fprintf(stderr, "mini_rm: resmgr_attach(%s, flags=0x%x) failed: %s\n",
                path, flags, strerror(errno));
        return 1;
    }
    printf("READY pid=%d path=%s label=%s flags=0x%x id=%d\n",
           (int)getpid(), path, g_label, flags, id);
    fflush(stdout);
    ctp = resmgr_context_alloc(dpp);
    while ((ctp = resmgr_block(ctp)) != NULL) {
        resmgr_handler(ctp);
    }
    fprintf(stderr, "mini_rm: resmgr_block failed: %s\n", strerror(errno));
    return 1;
}
