/* b1cycles: mean devctl latency via ClockCycles (corroborates B1).
 *
 * usage: b1cycles <device> <N>
 * Same read shape as bench-client (DCMD_I2C_SENDRECV, slave 0x50,
 * 1-byte addr phase 0x10, 2 recv bytes): opens once, issues N reads
 * back to back, times the whole batch with ClockCycles, converts with
 * SYSPAGE_ENTRY(qtime)->cycles_per_sec. Prints total/mean ns + errors.
 */
#include <devctl.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <hw/i2c.h>

#include <sys/neutrino.h>
#include <sys/syspage.h>

int main(int argc, char *argv[])
{
    const char *path;
    long n, i, errors = 0;
    int fd;
    uint64_t cps, c0, c1, mean_cyc;
    unsigned char buf[sizeof(i2c_sendrecv_t) + 2];
    i2c_sendrecv_t *h = (i2c_sendrecv_t *)buf;

    if (argc != 3) {
        fprintf(stderr, "usage: %s <device> <N>\n", argv[0]);
        return 2;
    }
    path = argv[1];
    n = atol(argv[2]);
    if (n < 1) {
        fprintf(stderr, "usage: %s <device> <N>\n", argv[0]);
        return 2;
    }
    fd = open(path, O_RDWR);
    if (fd < 0) {
        fprintf(stderr, "b1cycles: open(%s): %s\n", path,
                strerror(errno));
        return 1;
    }
    cps = SYSPAGE_ENTRY(qtime)->cycles_per_sec;
    if (cps == 0) {
        fprintf(stderr, "b1cycles: cycles_per_sec is 0\n");
        close(fd);
        return 1;
    }
    h->slave.addr = 0x50;
    h->slave.fmt = I2C_ADDRFMT_7BIT;
    h->send_len = 1;
    h->recv_len = 2;
    h->stop = 1;
    c0 = ClockCycles();
    for (i = 0; i < n; i++) {
        int rc;

        buf[sizeof(*h)] = 0x10; /* rx overwrites it in place */
        rc = devctl(fd, DCMD_I2C_SENDRECV, buf, sizeof(buf), NULL);
        if (rc != 0) {
            errors++;
        }
    }
    c1 = ClockCycles();
    close(fd);
    mean_cyc = (c1 - c0) / (uint64_t)n;
    printf("b1cycles: dev=%s n=%ld errors=%ld cps=%" PRIu64
           " mean_cyc=%" PRIu64 " mean_ns=%" PRIu64 "\n",
           path, n, errors, cps, mean_cyc,
           (uint64_t)(mean_cyc * 1000000000ULL / cps));
    return 0;
}
