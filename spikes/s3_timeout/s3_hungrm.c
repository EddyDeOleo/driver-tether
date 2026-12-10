/* S3 hung backend RM: S3_DCMD_HANG never returns, S3_DCMD_PING is instant.
 *
 * Usage: s3_hungrm [path=/dev/spike/s3hung] [label=HUNG]
 * RM skeleton identical to s2_rm.c (same header-grounded API).
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <sys/iofunc.h>
#include <sys/dispatch.h>

#include "s3_proto.h"

static const char *g_label = "HUNG";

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
    if (msg->i.dcmd == S3_DCMD_HANG) {
        fprintf(stderr, "hungrm: HANG entered, never returning\n");
        for (;;) {
            sleep(60);
        }
    }
    if (msg->i.dcmd == S3_DCMD_PING) {
        return EOK;
    }
    return iofunc_devctl_default(ctp, msg, ocb);
}

int main(int argc, char *argv[])
{
    const char *path = "/dev/spike/s3hung";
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
    (void)g_label;
    dpp = dispatch_create();
    if (dpp == NULL) {
        fprintf(stderr, "hungrm: dispatch_create failed: %s\n",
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
        fprintf(stderr, "hungrm: resmgr_attach(%s) failed: %s\n", path,
                strerror(errno));
        return 1;
    }
    printf("READY pid=%d path=%s id=%d\n", (int)getpid(), path, id);
    fflush(stdout);
    ctp = resmgr_context_alloc(dpp);
    while ((ctp = resmgr_block(ctp)) != NULL) {
        resmgr_handler(ctp);
    }
    fprintf(stderr, "hungrm: resmgr_block failed: %s\n", strerror(errno));
    return 1;
}
