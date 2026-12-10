/* S3 RM-path protocol shared by s3_hungrm.c, s3_proxy.c, s3_rmclient.c.
 *
 * Data replies use the S2 shape: [16B struct _io_devctl_reply][payload]
 * as ONE _RESMGR_PTR part. Errors are status-only returns.
 */
#ifndef S3_PROTO_H_INCLUDED
#define S3_PROTO_H_INCLUDED

#include <devctl.h>
#include <sys/types.h>

/* Backend (hungrm) commands. HANG never returns; PING returns EOK. */
#define S3_DCMD_HANG __DION(_DCMD_MISC, 0xE1)
#define S3_DCMD_PING __DION(_DCMD_MISC, 0xE2)

/* Proxy commands. FWD forwards HANG with a 200ms TimerTimeout (expect
 * ETIMEDOUT); PINGFWD forwards PING with no timeout (expect EOK);
 * IDENT returns the proxy's own pid+label. */
#define S3_DCMD_FWD __DION(_DCMD_MISC, 0xE3)
#define S3_DCMD_FWD2 __DION(_DCMD_MISC, 0xE6)
#define S3_DCMD_FWD3 __DION(_DCMD_MISC, 0xE7)
#define S3_DCMD_PINGFWD __DION(_DCMD_MISC, 0xE4)
#define S3_DCMD_IDENT __DIOTF(_DCMD_MISC, 0xE5, s3_ident_t)

typedef struct {
    pid_t pid;
    char label[64];
} s3_ident_t;

#define S3_FWD_TIMEOUT_MS 200

#endif
