/* T-11 client: malformed devctls must be rejected (rc != 0) without
 * harming the proxy. Prints one T11 line per case; exit 0 always (rows
 * are data for test-t11.sh to judge). */
#include <devctl.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <hw/i2c.h>

static int g_fd;

static void one(int caseno, int dcmd, void *buf, size_t n)
{
    int rc = devctl(g_fd, dcmd, buf, n, NULL);
    printf("T11 case=%d rc=%d\n", caseno, rc);
}

int main(int argc, char *argv[])
{
    const char *path = (argc > 1) ? argv[1] : "/dev/i2c0";
    /* Case 1: SENDRECV with nbytes < sizeof header. */
    unsigned char short_sr[10];
    /* Case 2: SEND with nbytes < sizeof header. */
    unsigned char short_s[8];
    /* Case 3/4/6: SENDRECV with bad lengths/address. */
    unsigned char sr[20 + 3000];
    /* Case 5/7: SEND with bad length/format. */
    unsigned char s[16 + 3000];
    /* Case 8: unknown dcmd. */
    unsigned char unk[32];
    /* Case 9: nbytes over the proxy cap. */
    unsigned char big[5000];
    /* Case 10: nbytes below 20+max(send,recv). */
    unsigned char tight[21];
    i2c_sendrecv_t *h = (i2c_sendrecv_t *)sr;
    i2c_send_t *hs = (i2c_send_t *)s;
    i2c_sendrecv_t *ht = (i2c_sendrecv_t *)tight;

    g_fd = open(path, O_RDWR);
    if (g_fd < 0) {
        printf("T11 open FAIL\n");
        return 1;
    }
    memset(short_sr, 0, sizeof(short_sr));
    one(1, DCMD_I2C_SENDRECV, short_sr, sizeof(short_sr));
    memset(short_s, 0, sizeof(short_s));
    one(2, DCMD_I2C_SEND, short_s, sizeof(short_s));

    memset(sr, 0, sizeof(sr));
    h->slave.addr = 0x50;
    h->slave.fmt = I2C_ADDRFMT_7BIT;
    h->send_len = 3000;
    h->recv_len = 4;
    h->stop = 1;
    one(3, DCMD_I2C_SENDRECV, sr, sizeof(sr));

    h->send_len = 2;
    h->recv_len = 3000;
    one(4, DCMD_I2C_SENDRECV, sr, sizeof(sr));

    memset(s, 0, sizeof(s));
    hs->slave.addr = 0x50;
    hs->slave.fmt = I2C_ADDRFMT_7BIT;
    hs->len = 3000;
    hs->stop = 1;
    one(5, DCMD_I2C_SEND, s, sizeof(s));

    memset(sr, 0, 64);
    h->slave.addr = 0x200;
    h->slave.fmt = I2C_ADDRFMT_7BIT;
    h->send_len = 2;
    h->recv_len = 4;
    h->stop = 1;
    one(6, DCMD_I2C_SENDRECV, sr, 64);

    memset(s, 0, 64);
    hs->slave.addr = 0x50;
    hs->slave.fmt = 99;
    hs->len = 2;
    hs->stop = 1;
    one(7, DCMD_I2C_SEND, s, 64);

    memset(unk, 0, sizeof(unk));
    one(8, (int)0x8010FFFF, unk, sizeof(unk));

    memset(big, 0, sizeof(big));
    hs = (i2c_send_t *)big;
    hs->slave.addr = 0x50;
    hs->slave.fmt = I2C_ADDRFMT_7BIT;
    hs->len = 2;
    hs->stop = 1;
    one(9, DCMD_I2C_SEND, big, sizeof(big));

    memset(tight, 0, sizeof(tight));
    ht->slave.addr = 0x50;
    ht->slave.fmt = I2C_ADDRFMT_7BIT;
    ht->send_len = 2;
    ht->recv_len = 4;
    ht->stop = 1;
    one(10, DCMD_I2C_SENDRECV, tight, sizeof(tight));

    printf("T11CLIENT_DONE\n");
    close(g_fd);
    return 0;
}
