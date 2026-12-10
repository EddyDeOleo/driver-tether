/* S1 I2C client: talks to /dev/i2cN using ONLY <hw/i2c.h> + devctl().
 *
 * Buffer layout used (derived from libi2c-master.a sendrecv.o disassembly,
 * then confirmed empirically - see README):
 *   SENDRECV: tx buffer = [i2c_sendrecv_t (20B)][send_len payload bytes],
 *             nbytes = 20 + max(send_len, recv_len); rx bytes come back
 *             at buf[20..20+recv_len) (overwrite the tx area).
 *   SEND:     tx buffer = [i2c_send_t (16B)][len payload bytes].
 */
#include <devctl.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <hw/i2c.h>

static void hexdump(const char *tag, const unsigned char *p, size_t n)
{
    size_t i;
    printf("%s (%zu bytes):", tag, n);
    for (i = 0; i < n; i++) {
        printf(" %02xh", p[i]);
    }
    printf("\n");
}

static size_t max_sz(size_t a, size_t b)
{
    return a > b ? a : b;
}

int main(int argc, char *argv[])
{
    const char *path = (argc > 1) ? argv[1] : "/dev/i2c0";
    int fd = open(path, O_RDWR);
    if (fd < 0) {
        printf("open(%s) failed: %s\n", path, strerror(errno));
        return 1;
    }
    printf("sizeof(i2c_send_t)=%zu sizeof(i2c_sendrecv_t)=%zu\n",
           sizeof(i2c_send_t), sizeof(i2c_sendrecv_t));

    /* 1) DRIVER_INFO */
    {
        i2c_driver_info_t info;
        memset(&info, 0, sizeof(info));
        int rc = devctl(fd, DCMD_I2C_DRIVER_INFO, &info, sizeof(info), NULL);
        printf("DRIVER_INFO rc=%d speed_mode=0x%x addr_mode=0x%x "
               "verbosity=%u caps=0x%x\n",
               rc, info.speed_mode, info.addr_mode, info.verbosity, info.caps);
        if (rc != 0) {
            printf("DRIVER_INFO failed: %s\n", strerror(errno));
            close(fd);
            return 1;
        }
    }

    /* 2) SEND 3 bytes */
    {
        static const unsigned char tx[3] = { 0x01, 0x02, 0x03 };
        unsigned char buf[sizeof(i2c_send_t) + sizeof(tx)];
        i2c_send_t *h = (i2c_send_t *)buf;
        h->slave.addr = 0x50;
        h->slave.fmt = I2C_ADDRFMT_7BIT;
        h->len = sizeof(tx);
        h->stop = 1;
        memcpy(buf + sizeof(*h), tx, sizeof(tx));
        int rc = devctl(fd, DCMD_I2C_SEND, buf, sizeof(buf), NULL);
        printf("SEND rc=%d%s%s\n", rc, rc == 0 ? "" : ": ",
               rc == 0 ? "" : strerror(errno));
        if (rc != 0) {
            close(fd);
            return 1;
        }
    }

    /* 3) SENDRECV: send DE AD, receive 4 (loopback => DE AD A2 A3) */
    {
        static const unsigned char tx[2] = { 0xDE, 0xAD };
        const size_t send_len = sizeof(tx);
        const size_t recv_len = 4;
        const size_t n = sizeof(i2c_sendrecv_t) + max_sz(send_len, recv_len);
        unsigned char *buf = malloc(n);
        i2c_sendrecv_t *h;
        int rc;
        if (buf == NULL) {
            printf("malloc failed\n");
            close(fd);
            return 1;
        }
        memset(buf, 0xCC, n);
        h = (i2c_sendrecv_t *)buf;
        h->slave.addr = 0x50;
        h->slave.fmt = I2C_ADDRFMT_7BIT;
        h->send_len = send_len;
        h->recv_len = recv_len;
        h->stop = 1;
        memcpy(buf + sizeof(*h), tx, send_len);
        rc = devctl(fd, DCMD_I2C_SENDRECV, buf, n, NULL);
        printf("SENDRECV rc=%d%s%s\n", rc, rc == 0 ? "" : ": ",
               rc == 0 ? "" : strerror(errno));
        hexdump("rx area", buf + sizeof(*h), recv_len);
        if (rc == 0 && recv_len == 4 && buf[20] == 0xDE && buf[21] == 0xAD &&
            buf[22] == 0xA2 && buf[23] == 0xA3) {
            printf("SENDRECV LOOPBACK OK\n");
        } else {
            printf("SENDRECV MISMATCH (see README)\n");
            hexdump("full buf", buf, n);
            free(buf);
            close(fd);
            return 1;
        }
        free(buf);
    }

    /* 4) STATUS */
    {
        i2c_status_t st = 0;
        int rc = devctl(fd, DCMD_I2C_STATUS, &st, sizeof(st), NULL);
        printf("STATUS rc=%d status=0x%x\n", rc, (unsigned int)st);
    }

    close(fd);
    printf("S1 CLIENT ALL OK\n");
    return 0;
}
