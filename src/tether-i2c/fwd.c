/* DriverTether forwarding core: validate + forward I2C devctls.
 *
 * Buffer layouts (Day 1, spikes/s1_i2c, confirmed empirically):
 *   SEND:     [i2c_send_t 16B][len payload], nbytes = 16 + len
 *   SENDRECV: [i2c_sendrecv_t 20B][send_len payload],
 *             nbytes = 20 + max(send_len, recv_len); rx returns at buf+20.
 */
#include <devctl.h>
#include <errno.h>
#include <stddef.h>
#include <stdint.h>

#include <hw/i2c.h>

#include "tether.h"

/* Compile-time contract checks (Day 1 measured these on x86_64). */
typedef char check_send_t[sizeof(i2c_send_t) == 16 ? 1 : -1];
typedef char check_sendrecv_t[sizeof(i2c_sendrecv_t) == 20 ? 1 : -1];
typedef char check_addr_t[sizeof(i2c_addr_t) == 8 ? 1 : -1];

/* Slave address sanity: 7-bit fits 0x7F, 10-bit fits 0x3FF (by I2C
 * definition); fmt must be one of the two hw/i2c.h enum values
 * (I2C_ADDRFMT_10BIT=1, I2C_ADDRFMT_7BIT=2). */
static int check_slave(const i2c_addr_t *s)
{
    if (s->fmt == (unsigned)I2C_ADDRFMT_7BIT) {
        return s->addr <= 0x7FU ? EOK : EINVAL;
    }
    if (s->fmt == (unsigned)I2C_ADDRFMT_10BIT) {
        return s->addr <= 0x3FFU ? EOK : EINVAL;
    }
    return EINVAL;
}

int fwd_send(int befd, unsigned char *data, size_t nbytes)
{
    const i2c_send_t *h;
    int rc;

    if (data == NULL || befd < 0) {
        return EINVAL;
    }
    if (nbytes < sizeof(*h) || nbytes > TETHER_MAX_NBYTES) {
        return EINVAL;
    }
    h = (const i2c_send_t *)data;
    if (h->len > TETHER_MAX_PAYLOAD ||
        (size_t)h->len + sizeof(*h) > nbytes) {
        return EINVAL;
    }
    if (check_slave(&h->slave) != EOK) {
        return EINVAL;
    }
    /* Forward the client buffer as-is (no rx data for SEND). */
    rc = devctl(befd, DCMD_I2C_SEND, data, nbytes, NULL);
    return rc;
}

int fwd_sendrecv(int befd, unsigned char *data, size_t nbytes)
{
    const i2c_sendrecv_t *h;
    int rc;

    if (data == NULL || befd < 0) {
        return EINVAL;
    }
    if (nbytes < sizeof(*h) || nbytes > TETHER_MAX_NBYTES) {
        return EINVAL;
    }
    h = (const i2c_sendrecv_t *)data;
    if (h->send_len > TETHER_MAX_PAYLOAD ||
        h->recv_len > TETHER_MAX_PAYLOAD ||
        (size_t)h->send_len + sizeof(*h) > nbytes ||
        (size_t)h->recv_len + sizeof(*h) > nbytes) {
        return EINVAL;
    }
    if (check_slave(&h->slave) != EOK) {
        return EINVAL;
    }
    /* Forward in place; on success rx bytes land at data+20 (Day 1). */
    rc = devctl(befd, DCMD_I2C_SENDRECV, data, nbytes, NULL);
    return rc;
}
