/* S2 minimal resource manager for pathname-interposition experiments.
 *
 * Usage: s2_rm [path=/dev/spike/test] [label=UNLABELED] [flags=none]
 *   flags: none | before | after   (maps to 0, _RESMGR_FLAG_BEFORE,
 *   _RESMGR_FLAG_AFTER from sys/resmgr.h:222-223)
 *
 * Serves open/close via iofunc defaults and one custom read handler
 * returning "pid=<pid> label=<label>\n" (then EOF). Prints one READY line
 * to stdout on successful attach so experiments can capture pid + id.
 * NOTE: a custom-devctl variant was tried first but the reply payload
 * never reached the client (see README); read() works.
 *
 * API grounding (QNX SDP 8.0 headers):
 *   dispatch_create ......... sys/dispatch.h:186
 *   resmgr_attach ........... sys/dispatch.h:100-103
 *   resmgr_context_alloc .... sys/dispatch.h:104
 *   resmgr_block ............ sys/dispatch.h:105
 *   resmgr_handler .......... sys/dispatch.h:107
 *   iofunc_func_init ........ sys/iofunc.h:464
 *   iofunc_attr_init ........ sys/iofunc.h:510-511
 *   iofunc_ocb_calloc ....... sys/iofunc.h:505
 *   iofunc_open_default ..... sys/iofunc.h:480
 *   iofunc_read_verify ...... sys/iofunc.h:529
 *   iofunc_ocb_t.offset ..... sys/iofunc.h:247
 *   _RESMGR_CONNECT_NFUNCS .. sys/resmgr.h:166
 *   _RESMGR_IO_NFUNCS ....... sys/resmgr.h:209
 *   _RESMGR_PTR ............. sys/resmgr.h:216
 *   io_devctl_t ............. sys/iomsg.h:598-601
 *   _FTYPE_ANY .............. sys/ftype.h:31
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>

#include "s2_proto.h"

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
    /* Reply = [16B _io_devctl_reply][payload], mimicking libi2c-master.a
     * (send.o: zero 16B, hdr.nbytes=len, one _RESMGR_PTR part). Static:
     * _RESMGR_PTR data must outlive the handler return. */
    static struct {
        struct _io_devctl_reply hdr;
        s2_ident_t ident;
    } rep;
    int n;

    (void)ocb;
    if (msg->i.dcmd != S2_DCMD_IDENT) {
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
    const char *path = "/dev/spike/test";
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
        fprintf(stderr, "s2_rm: bad flags '%s' (want none|before|after)\n",
                flagstr);
        return 2;
    }

    dpp = dispatch_create();
    if (dpp == NULL) {
        fprintf(stderr, "s2_rm: dispatch_create failed: %s\n",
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
        fprintf(stderr, "s2_rm: resmgr_attach(%s, flags=0x%x) failed: %s\n",
                path, flags, strerror(errno));
        return 1;
    }
    printf("READY pid=%d path=%s label=%s flags=0x%x id=%d\n", (int)getpid(),
           path, g_label, flags, id);
    fflush(stdout);

    ctp = resmgr_context_alloc(dpp);
    while ((ctp = resmgr_block(ctp)) != NULL) {
        resmgr_handler(ctp);
    }
    fprintf(stderr, "s2_rm: resmgr_block failed: %s\n", strerror(errno));
    return 1;
}
