/* Codelab step 3/4 client: one timed devctl() to an RM path.
 *
 * Usage: rm_tmo [path] [hang|ping] [timeout_ms=200]
 * timeout_ms = 0 means "no timer at all" (pure blocking call).
 * Prints rc + errno + elapsed ns. devctl() returns 0 or an errno.
 *
 * API grounding (sys/neutrino.h): TimerTimeout :908,
 * _NTO_TIMEOUT_SEND/_NTO_TIMEOUT_REPLY :122-123. SIGEV_UNBLOCK:
 * sys/siginfo.h:69.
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

#include "rm_proto.h"

int main(int argc, char *argv[])
{
    const char *path = "/dev/codelab/hung";
    int dcmd = RM_DCMD_PING;
    int timeout_ms = 200;
    struct timespec t0, t1;
    int fd, rc;

    if (argc > 1) {
        path = argv[1];
    }
    if (argc > 2 && strcmp(argv[2], "hang") == 0) {
        dcmd = RM_DCMD_HANG;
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
    if (timeout_ms > 0) {
        struct sigevent ev;
        _Uint64t ntime;

        memset(&ev, 0, sizeof(ev));
        ev.sigev_notify = SIGEV_UNBLOCK;
        ntime = (unsigned long long)timeout_ms * 1000000ULL;
        if (TimerTimeout(CLOCK_MONOTONIC,
                         _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, &ev,
                         &ntime, NULL) != 0) {
            printf("TimerTimeout FAILED: %s\n", strerror(errno));
            close(fd);
            return 1;
        }
        printf("timer armed: D=%d ms\n", timeout_ms);
    } else {
        printf("no timer: blocking call\n");
    }
    /* NOTE: devctl() returns 0 or the errno itself; it does not set
     * the errno variable, so only rc is meaningful here. */
    clock_gettime(CLOCK_MONOTONIC, &t0);
    rc = devctl(fd, dcmd, NULL, 0, NULL);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    printf("rm_tmo dcmd=0x%x rc=%d(%s) elapsed_ns=%" PRId64 "\n",
           (unsigned)dcmd, rc, rc != 0 ? strerror(rc) : "OK",
           (int64_t)((t1.tv_sec - t0.tv_sec) * 1000000000LL +
                     (t1.tv_nsec - t0.tv_nsec)));
    close(fd);
    return 0;
}
