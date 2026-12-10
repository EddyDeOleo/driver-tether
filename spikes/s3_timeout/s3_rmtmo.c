/* S3 SEND-state probe: ONE timed devctl() to an RM path.
 * Usage: s3_rmtmo [path] [ping|hang] [timeout_ms=200]
 * Prints rc/errno/elapsed. Used against a wedged RM (SEND never received).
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

#include <sys/neutrino.h>

#include "s3_proto.h"

int main(int argc, char *argv[])
{
    const char *path = "/dev/spike/s3hung";
    int dcmd = S3_DCMD_PING;
    int timeout_ms = 200;
    struct sigevent ev;
    _Uint64t ntime;
    struct timespec t0, t1;
    int fd, rc, e;

    if (argc > 1) {
        path = argv[1];
    }
    if (argc > 2 && strcmp(argv[2], "hang") == 0) {
        dcmd = S3_DCMD_HANG;
    }
    if (argc > 2 && strcmp(argv[2], "fwd") == 0) {
        dcmd = S3_DCMD_FWD; /* for calling the proxy (path=proxy path) */
    }
    if (argc > 3) {
        timeout_ms = atoi(argv[3]);
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    fd = open(path, O_RDWR);
    if (fd < 0) {
        printf("open FAILED: %s\n", strerror(errno));
        return 1;
    }
    memset(&ev, 0, sizeof(ev));
    ev.sigev_notify = SIGEV_UNBLOCK;
    ntime = (unsigned long long)timeout_ms * 1000000ULL;
    TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, &ev,
                 &ntime, NULL);
    clock_gettime(CLOCK_MONOTONIC, &t0);
    rc = devctl(fd, dcmd, NULL, 0, NULL);
    e = errno;
    clock_gettime(CLOCK_MONOTONIC, &t1);
    printf("rmtmo dcmd=0x%x rc=%d elapsed_ns=%" PRId64 "\n", (unsigned)dcmd,
           rc,
           (int64_t)(t1.tv_sec - t0.tv_sec) * 1000000000LL +
               (int64_t)(t1.tv_nsec - t0.tv_nsec));
    (void)e;
    close(fd);
    return 0;
}
