/* S3 RM-path client: measures FWD (expect ~200ms ETIMEDOUT x N),
 * IDENT before/after (thread released?), PINGFWD (fast path).
 * Usage: s3_rmclient [proxy_path] [fwd_iters=10]
 */
#include <devctl.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "s3_proto.h"

static int64_t ts_diff_ns(const struct timespec *a, const struct timespec *b)
{
    return (int64_t)(b->tv_sec - a->tv_sec) * 1000000000LL +
           (int64_t)(b->tv_nsec - a->tv_nsec);
}

static void do_ident(int fd, const char *tag)
{
    s3_ident_t ident;
    memset(&ident, 0, sizeof(ident));
    if (devctl(fd, S3_DCMD_IDENT, &ident, sizeof(ident), NULL) == 0) {
        printf("%s IDENT ok pid=%d label=%s\n", tag, (int)ident.pid,
               ident.label);
    } else {
        printf("%s IDENT FAILED: %s\n", tag, strerror(errno));
    }
}

int main(int argc, char *argv[])
{
    const char *path = "/dev/spike/s3proxy";
    int iters = 10;
    int fd, i;

    if (argc > 1) {
        path = argv[1];
    }
    if (argc > 2) {
        iters = atoi(argv[2]);
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    fd = open(path, O_RDWR);
    if (fd < 0) {
        printf("open(%s) FAILED: %s\n", path, strerror(errno));
        return 1;
    }
    /* Order matters: PINGFWD first (backend fresh), then FWDs wedge the
     * single-threaded backend forever, then IDENT proves the proxy thread
     * was released by the timeout. */
    do_ident(fd, "pre");
    for (i = 0; i < 3; i++) {
        struct timespec t0, t1;
        int rc, e;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        rc = devctl(fd, S3_DCMD_PINGFWD, NULL, 0, NULL);
        e = errno;
        clock_gettime(CLOCK_MONOTONIC, &t1);
        printf("pingfwd=%d rc=%d errno=%d(%s) elapsed_ns=%" PRId64 "\n", i,
               rc, e, strerror(e), ts_diff_ns(&t0, &t1));
    }
    for (i = 0; i < 3; i++) {
        struct timespec t0, t1;
        int rc, e;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        rc = devctl(fd, S3_DCMD_FWD2, NULL, 0, NULL);
        e = errno;
        clock_gettime(CLOCK_MONOTONIC, &t1);
        printf("fwd2=%d rc=%d errno=%d(%s) elapsed_ns=%" PRId64 "\n", i, rc,
               e, strerror(e), ts_diff_ns(&t0, &t1));
    }
    for (i = 0; i < iters; i++) {
        struct timespec t0, t1;
        int rc, e;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        rc = devctl(fd, S3_DCMD_FWD, NULL, 0, NULL);
        e = errno;
        clock_gettime(CLOCK_MONOTONIC, &t1);
        printf("fwd=%d rc=%d errno=%d(%s) elapsed_ns=%" PRId64 "\n", i, rc,
               e, strerror(e), ts_diff_ns(&t0, &t1));
    }
    do_ident(fd, "post");
    close(fd);
    return 0;
}
