/* S5 client: one timed devctl (hang|ping) to the pool RM. */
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

#define S5_DCMD_HANG __DION(_DCMD_MISC, 0xE8)
#define S5_DCMD_PING __DION(_DCMD_MISC, 0xE9)

int main(int argc, char *argv[])
{
    const char *path = "/dev/spike/s5pool";
    int dcmd = S5_DCMD_PING;
    struct timespec t0, t1;
    int fd, rc;

    if (argc > 1) {
        path = argv[1];
    }
    if (argc > 2 && strcmp(argv[2], "hang") == 0) {
        dcmd = S5_DCMD_HANG;
    }
    fd = open(path, O_RDWR);
    if (fd < 0) {
        printf("open FAILED: %s\n", strerror(errno));
        return 1;
    }
    clock_gettime(CLOCK_MONOTONIC, &t0);
    rc = devctl(fd, dcmd, NULL, 0, NULL);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    printf("s5 dcmd=0x%x rc=%d elapsed_ns=%" PRId64 "\n", (unsigned)dcmd, rc,
           (int64_t)(t1.tv_sec - t0.tv_sec) * 1000000000LL +
               (int64_t)(t1.tv_nsec - t0.tv_nsec));
    close(fd);
    return 0;
}
