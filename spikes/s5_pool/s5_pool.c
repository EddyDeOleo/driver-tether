/* S5 pool RM: thread pool (lo=2,hi=3,max=4) + 10s-blocking HANG handler.
 *
 * Usage: s5_pool [path=/dev/spike/s5pool]
 * S5_DCMD_HANG: sleep(10), return EOK (ties up a pool thread).
 * S5_DCMD_PING: immediate EOK.
 * More concurrent HANGs than max threads => excess + later PINGs queue.
 *
 * API grounding (sys/dispatch.h): thread_pool_attr_t :230, create :256,
 * start :257, THREAD_POOL_*_T defaults :217-223 (PARAM overridden to
 * resmgr_context_t below), resmgr_unblock :106.
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <sys/iofunc.h>

#define THREAD_POOL_PARAM_T resmgr_context_t
#include <sys/dispatch.h>

#include <devctl.h>

#define S5_DCMD_HANG __DION(_DCMD_MISC, 0xE8)
#define S5_DCMD_PING __DION(_DCMD_MISC, 0xE9)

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
    if (msg->i.dcmd == S5_DCMD_HANG) {
        fprintf(stderr, "pool: HANG start\n");
        sleep(10);
        fprintf(stderr, "pool: HANG done\n");
        return EOK;
    }
    if (msg->i.dcmd == S5_DCMD_PING) {
        return EOK;
    }
    return iofunc_devctl_default(ctp, msg, ocb);
}

/* Exact-signature wrappers for the pool slots (avoids const-mismatch). */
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
    const char *path = "/dev/spike/s5pool";
    dispatch_t *dpp;
    resmgr_attr_t rattr;
    resmgr_connect_funcs_t connect_funcs;
    resmgr_io_funcs_t io_funcs;
    iofunc_attr_t attr;
    thread_pool_attr_t pool_attr;
    thread_pool_t *pool;
    int id;

    if (argc > 1) {
        path = argv[1];
    }
    dpp = dispatch_create();
    if (dpp == NULL) {
        fprintf(stderr, "pool: dispatch_create failed: %s\n",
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
        fprintf(stderr, "pool: resmgr_attach(%s) failed: %s\n", path,
                strerror(errno));
        return 1;
    }
    memset(&pool_attr, 0, sizeof(pool_attr));
    pool_attr.handle = dpp;
    pool_attr.block_func = pool_block;
    pool_attr.unblock_func = resmgr_unblock;
    pool_attr.handler_func = pool_handler;
    pool_attr.context_alloc = pool_alloc;
    pool_attr.context_free = pool_free;
    pool_attr.lo_water = 2;
    pool_attr.hi_water = 3;
    pool_attr.maximum = 4;
    pool_attr.increment = 1;
    pool = thread_pool_create(&pool_attr, 0);
    if (pool == NULL) {
        fprintf(stderr, "pool: thread_pool_create failed: %s\n",
                strerror(errno));
        return 1;
    }
    printf("READY pid=%d path=%s id=%d lo=2 hi=3 max=4\n", (int)getpid(),
           path, id);
    fflush(stdout);
    if (thread_pool_start(pool) != 0) {
        fprintf(stderr, "pool: thread_pool_start failed: %s\n",
                strerror(errno));
        return 1;
    }
    /* thread_pool_start() returns (pool runs on its own threads);
     * main must linger or the process (and path) vanishes. */
    for (;;) {
        sleep(3600);
    }
    return 0;
}
