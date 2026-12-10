/* S3 T1 client: IDENT + FWD3(raw-target)x3 + IDENT on the proxy. */
#include <devctl.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "s3_proto.h"

static int64_t ts_diff_ns(const struct timespec *a, const struct timespec *b)
{
    return (int64_t)(b->tv_sec - a->tv_sec) * 1000000000LL +
           (int64_t)(b->tv_nsec - a->tv_nsec);
}

int main(int argc, char *argv[])
{
    const char *path = "/dev/spike/s3proxy";
    int fd, i;

    if (argc > 1) {
        path = argv[1];
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    fd = open(path, O_RDWR);
    if (fd < 0) {
        printf("open(%s) FAILED: %s\n", path, strerror(errno));
        return 1;
    }
    for (i = 0; i < 3; i++) {
        struct timespec t0, t1;
        int rc, e;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        rc = devctl(fd, S3_DCMD_FWD3, NULL, 0, NULL);
        e = errno;
        clock_gettime(CLOCK_MONOTONIC, &t1);
        printf("fwd3=%d rc=%d errno=%d(%s) elapsed_ns=%" PRId64 "\n", i, rc,
               e, strerror(e), ts_diff_ns(&t0, &t1));
    }
    close(fd);
    printf("T1DONE\n");
    return 0;
}
