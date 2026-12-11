/* bench-client: scripted I2C traffic + latency oracle.
 *
 * Opens a device path (backend directly or the proxy, identically) and
 * issues N DCMD_I2C_SENDRECV reads (mode read) or DCMD_I2C_SEND writes
 * (mode write) at a paced rate. One CSV row per call goes to the -o file
 * (or stdout): iter,start_ns,elapsed_ns,rc. A SUMMARY line with
 * n/errors/min/p50/p99/max plus clock_getres goes to stderr, so scripts
 * can gate on the worst case without parsing CSV. Exits 0 unless a fatal
 * local error (open, malloc, bad args) occurs; per-call I2C errors are
 * data rows, not fatal.
 *
 * Reads target register 0x10 (2 bytes); writes store iter&0xFF at 0x20.
 * Timings: CLOCK_MONOTONIC; label all numbers "QEMU/TCG, not real hw".
 */
#include <devctl.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <hw/i2c.h>

static long long now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000000000LL + (long long)t.tv_nsec;
}

static int cmp_ll(const void *a, const void *b)
{
    long long x = *(const long long *)a, y = *(const long long *)b;
    return (x > y) - (x < y);
}

static void usage(const char *prog)
{
    fprintf(stderr, "usage: %s <device> [-n N] [-r Hz] [-m read|write] "
            "[-o csv] [-s slave] [-W val]\n", prog);
}

int main(int argc, char *argv[])
{
    const char *path = NULL;
    const char *csv_path = NULL;
    const char *mode = "read";
    long n = 1000;
    long hz = 100;
    long slave = 0x50;
    long wval = -1; /* fixed write byte; default iter&0xFF */
    int fd, i, is_write;
    long long *el = NULL;
    long errors = 0;
    FILE *csv = stdout;
    struct timespec gap;
    int arg;

    for (arg = 1; arg < argc; arg++) {
        if (path == NULL && argv[arg][0] != '-') {
            path = argv[arg];
        } else if (strcmp(argv[arg], "-n") == 0 && arg + 1 < argc) {
            n = atol(argv[++arg]);
        } else if (strcmp(argv[arg], "-r") == 0 && arg + 1 < argc) {
            hz = atol(argv[++arg]);
        } else if (strcmp(argv[arg], "-m") == 0 && arg + 1 < argc) {
            mode = argv[++arg];
        } else if (strcmp(argv[arg], "-o") == 0 && arg + 1 < argc) {
            csv_path = argv[++arg];
        } else if (strcmp(argv[arg], "-s") == 0 && arg + 1 < argc) {
            slave = strtol(argv[++arg], NULL, 0);
        } else if (strcmp(argv[arg], "-W") == 0 && arg + 1 < argc) {
            wval = strtol(argv[++arg], NULL, 0);
        } else {
            usage(argv[0]);
            return 2;
        }
    }
    if (path == NULL || n < 1 || hz < 1 || slave < 0 || slave > 0x7F ||
        wval < -1 || wval > 0xFF ||
        (strcmp(mode, "read") != 0 && strcmp(mode, "write") != 0)) {
        usage(argv[0]);
        return 2;
    }
    is_write = strcmp(mode, "write") == 0;
    fd = open(path, O_RDWR);
    if (fd < 0) {
        fprintf(stderr, "bench: open(%s): %s\n", path, strerror(errno));
        return 1;
    }
    if (csv_path != NULL) {
        csv = fopen(csv_path, "w");
        if (csv == NULL) {
            fprintf(stderr, "bench: fopen(%s): %s\n", csv_path,
                    strerror(errno));
            close(fd);
            return 1;
        }
    }
    el = malloc((size_t)n * sizeof(*el));
    if (el == NULL) {
        fprintf(stderr, "bench: malloc failed\n");
        if (csv != stdout) {
            fclose(csv);
        }
        close(fd);
        return 1;
    }
    gap.tv_sec = 0;
    gap.tv_nsec = 1000000000L / hz;
    fprintf(stderr, "bench: dev=%s mode=%s n=%ld rate=%ld slave=0x%lx\n",
            path, mode, n, hz, slave);
    {
        struct timespec res;
        if (clock_getres(CLOCK_MONOTONIC, &res) == 0) {
            fprintf(stderr, "bench: clock_getres=%ldns\n",
                    res.tv_sec * 1000000000L + res.tv_nsec);
        }
    }
    for (i = 0; i < n; i++) {
        long long t0 = now_ns();
        int rc;

        if (is_write) {
            unsigned char buf[sizeof(i2c_send_t) + 2];
            i2c_send_t *h = (i2c_send_t *)buf;
            h->slave.addr = (unsigned)slave;
            h->slave.fmt = I2C_ADDRFMT_7BIT;
            h->len = 2;
            h->stop = 1;
            buf[sizeof(*h)] = 0x20;
            buf[sizeof(*h) + 1] = (wval >= 0) ? (unsigned char)wval :
                                  (unsigned char)(i & 0xFF);
            rc = devctl(fd, DCMD_I2C_SEND, buf, sizeof(buf), NULL);
        } else {
            unsigned char buf[sizeof(i2c_sendrecv_t) + 2];
            i2c_sendrecv_t *h = (i2c_sendrecv_t *)buf;
            h->slave.addr = (unsigned)slave;
            h->slave.fmt = I2C_ADDRFMT_7BIT;
            h->send_len = 1;
            h->recv_len = 2;
            h->stop = 1;
            buf[sizeof(*h)] = 0x10;
            rc = devctl(fd, DCMD_I2C_SENDRECV, buf, sizeof(buf), NULL);
        }
        el[i] = now_ns() - t0;
        if (rc != 0) {
            errors++;
        }
        fprintf(csv, "%d,%lld,%lld,%d\n", i, t0, el[i], rc);
        if (i + 1 < n) {
            nanosleep(&gap, NULL);
        }
    }
    if (csv != stdout) {
        fclose(csv);
    }
    close(fd);
    qsort(el, (size_t)n, sizeof(*el), cmp_ll);
    fprintf(stderr, "SUMMARY n=%ld errors=%ld min=%lld p50=%lld p99=%lld "
            "max=%lld\n", n, errors, el[0], el[n / 2],
            el[(99 * n) / 100], el[n - 1]);
    free(el);
    return 0;
}
