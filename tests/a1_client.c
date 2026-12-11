/* A1 oracle client: fixed SEND/SENDRECV transactions, deterministic output.
 * Run against the backend directly and through the proxy with the same seed;
 * outputs must be byte-identical (modulo the path line). */
#include <devctl.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <hw/i2c.h>

static void one_send(int fd, unsigned seed, unsigned len)
{
    unsigned char *buf = malloc(sizeof(i2c_send_t) + len);
    i2c_send_t *h;
    unsigned i;
    int rc;

    if (buf == NULL) {
        printf("SEND len=%u malloc FAILED\n", len);
        exit(1);
    }
    h = (i2c_send_t *)buf;
    h->slave.addr = 0x50;
    h->slave.fmt = I2C_ADDRFMT_7BIT;
    h->len = len;
    h->stop = 1;
    for (i = 0; i < len; i++) {
        buf[sizeof(*h) + i] = (unsigned char)(seed + i);
    }
    {
        int info = -1;
        rc = devctl(fd, DCMD_I2C_SEND, buf, sizeof(*h) + len, &info);
        printf("SEND len=%u rc=%d info=%d\n", len, rc, info);
    }
    free(buf);
}

static void one_sendrecv(int fd, unsigned seed, unsigned slen, unsigned rlen)
{
    size_t n = sizeof(i2c_sendrecv_t) +
               (slen > rlen ? slen : rlen);
    unsigned char *buf = malloc(n);
    i2c_sendrecv_t *h;
    unsigned i;
    int rc;

    if (buf == NULL) {
        printf("SENDRECV s=%u r=%u malloc FAILED\n", slen, rlen);
        exit(1);
    }
    h = (i2c_sendrecv_t *)buf;
    h->slave.addr = 0x50;
    h->slave.fmt = I2C_ADDRFMT_7BIT;
    h->send_len = slen;
    h->recv_len = rlen;
    h->stop = 1;
    for (i = 0; i < slen; i++) {
        buf[sizeof(*h) + i] = (unsigned char)(seed + i);
    }
    {
        int info = -1;
        rc = devctl(fd, DCMD_I2C_SENDRECV, buf, n, &info);
        printf("SENDRECV s=%u r=%u rc=%d info=%d rx=", slen, rlen, rc, info);
    }
    if (rc == 0) {
        for (i = 0; i < rlen; i++) {
            printf("%02x", buf[sizeof(*h) + i]);
        }
    }
    printf("\n");
    free(buf);
}

int main(int argc, char *argv[])
{
    const char *path = (argc > 1) ? argv[1] : "/dev/i2c0";
    unsigned seed = (argc > 2) ? (unsigned)atoi(argv[2]) : 1;
    int fd = open(path, O_RDWR);

    if (fd < 0) {
        printf("open(%s) FAILED: %s\n", path, strerror(errno));
        return 1;
    }
    printf("path=%s seed=%u\n", path, seed);
    one_send(fd, seed, 3);
    one_send(fd, seed + 10, 64);
    one_sendrecv(fd, seed, 2, 4);
    one_sendrecv(fd, seed + 1, 64, 64);
    one_sendrecv(fd, seed + 2, 1, 1);
    one_sendrecv(fd, seed + 3, 0, 8);
    one_sendrecv(fd, seed + 4, 8, 0);
    close(fd);
    printf("A1CLIENT_DONE\n");
    return 0;
}
