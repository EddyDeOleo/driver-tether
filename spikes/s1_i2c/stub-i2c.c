/* S1 stub I2C driver: software-only loopback behind libi2c-master.a.
 *
 * Evidence grounding (all local, QNX SDP 8.0 at C:\Users\User\qnx800):
 * - Interface: target/qnx/usr/include/hw/i2c.h (i2c_master_funcs_t,
 *   i2c_master_getfuncs_f, I2C_ADD_FUNC, DCMD_I2C_*).
 * - Framework: target/qnx/x86_64/lib/libi2c-master.a provides T main and
 *   needs U i2c_master_getfuncs (see libi2c-master-nm.txt). It registers
 *   "/dev/i2c%d" (see libi2c-master-strings.txt).
 * - This file provides ONLY i2c_master_getfuncs + static helpers; main()
 *   comes from the library. No hardware is touched.
 */
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include <hw/i2c.h>

#define STUB_BUF_SIZE 512

typedef struct {
    unsigned int slave_addr;
    unsigned int speed;
    unsigned char buf[STUB_BUF_SIZE];
    unsigned int buflen;
    unsigned int counter;
} stub_ctx_t;

static int stub_version_info(i2c_libversion_t *version)
{
    if (version == NULL) {
        return -1;
    }
    version->major = 1;
    version->minor = 0;
    version->revision = 0;
    return 0;
}

static void *stub_init(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    stub_ctx_t *ctx = calloc(1, sizeof(*ctx));
    if (ctx != NULL) {
        ctx->slave_addr = 0x50;
        ctx->speed = 100000;
        memset(ctx->buf, 0xA5, sizeof(ctx->buf));
        ctx->buflen = sizeof(ctx->buf);
    }
    return ctx;
}

static void stub_fini(void *hdl)
{
    free(hdl);
}

static i2c_status_t stub_send(void *hdl, void *buf, unsigned int len,
                              unsigned int stop)
{
    (void)stop;
    stub_ctx_t *ctx = hdl;
    if (ctx == NULL || (buf == NULL && len != 0)) {
        return I2C_STATUS_ERROR;
    }
    if (len > sizeof(ctx->buf)) {
        len = sizeof(ctx->buf);
    }
    if (len != 0) {
        memcpy(ctx->buf, buf, len);
    }
    ctx->buflen = len;
    ctx->counter++;
    return I2C_STATUS_DONE;
}

static i2c_status_t stub_recv(void *hdl, void *buf, unsigned int len,
                              unsigned int stop)
{
    (void)stop;
    stub_ctx_t *ctx = hdl;
    unsigned int i;
    if (ctx == NULL || (buf == NULL && len != 0)) {
        return I2C_STATUS_ERROR;
    }
    /* Loop back the last sent bytes; fill the rest with a pattern. */
    for (i = 0; i < len; i++) {
        if (i < ctx->buflen) {
            ((unsigned char *)buf)[i] = ctx->buf[i];
        } else {
            ((unsigned char *)buf)[i] = (unsigned char)(0xA0 + (i & 0x0F));
        }
    }
    return I2C_STATUS_DONE;
}

static int stub_abort(void *hdl, int rcvid)
{
    (void)hdl;
    (void)rcvid;
    return 0;
}

static int stub_set_slave_addr(void *hdl, unsigned int addr,
                               i2c_addrfmt_t fmt)
{
    stub_ctx_t *ctx = hdl;
    (void)fmt;
    if (ctx == NULL) {
        return -1;
    }
    ctx->slave_addr = addr;
    return 0;
}

static int stub_set_bus_speed(void *hdl, unsigned int speed,
                              unsigned int *ospeed)
{
    stub_ctx_t *ctx = hdl;
    if (ctx == NULL) {
        return -1;
    }
    ctx->speed = speed;
    if (ospeed != NULL) {
        *ospeed = speed;
    }
    return 0;
}

static int stub_driver_info(void *hdl, i2c_driver_info_t *info)
{
    (void)hdl;
    if (info == NULL) {
        return -1;
    }
    info->speed_mode = (unsigned int)(I2C_SPEED_STANDARD | I2C_SPEED_FAST);
    info->addr_mode = (unsigned int)I2C_ADDRFMT_7BIT;
    info->verbosity = 0;
    info->caps = 0; /* no FORCE_STOP: plain send/recv path, xfer optional */
    return 0;
}

static int stub_ctl(void *hdl, int cmd, void *msg, int msglen, int *nbytes,
                    int *info)
{
    (void)hdl;
    (void)cmd;
    (void)msg;
    (void)msglen;
    (void)nbytes;
    (void)info;
    return ENOSYS;
}

static int stub_bus_reset(void *hdl)
{
    stub_ctx_t *ctx = hdl;
    if (ctx == NULL) {
        return EIO;
    }
    ctx->buflen = 0;
    return EOK;
}

static i2c_status_t stub_xfer(void *const hdl, void *const send_buf,
                              const uint32_t send_len, void *const recv_buf,
                              const uint32_t recv_len)
{
    i2c_status_t st;
    st = stub_send(hdl, send_buf, send_len, 0);
    if (st != I2C_STATUS_DONE) {
        return st;
    }
    return stub_recv(hdl, recv_buf, recv_len, 1);
}

/* Entry point required by libi2c-master.a (U i2c_master_getfuncs). */
int i2c_master_getfuncs(i2c_master_funcs_t *funcs, int tabsize)
{
    if (funcs == NULL) {
        return -1;
    }
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, version_info, stub_version_info,
                 tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, init, stub_init, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, fini, stub_fini, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, send, stub_send, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, recv, stub_recv, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, abort, stub_abort, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, set_slave_addr, stub_set_slave_addr,
                 tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, set_bus_speed, stub_set_bus_speed,
                 tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, driver_info, stub_driver_info,
                 tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, ctl, stub_ctl, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, bus_reset, stub_bus_reset, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, xfer, stub_xfer, tabsize);
    return 0;
}
