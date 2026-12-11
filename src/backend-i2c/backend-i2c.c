/* backend-i2c: production software-only I2C driver behind libi2c-master.
 *
 * Built exactly like the Day-1 spike (spikes/s1_i2c/stub-i2c.c): this file
 * provides ONLY i2c_master_getfuncs + static helpers; main()/resmgr comes
 * from target/qnx/x86_64/lib/libi2c-master.a (framework CLI: only
 * "--u N" (unit -> /dev/i2cN) and "--b N" (speed); anything else is
 * ignored or rejected by the framework - do not add custom options).
 * Build: qcc ... backend-i2c.c -li2c-master -lsecpol (see make-all.bat).
 *
 * Simulated register model (deterministic, no hardware):
 * - 256 byte registers, all zero after init/bus_reset.
 * - send([addr]) (len==1): address phase, sets reg_ptr, not counted.
 * - send([addr, v0, v1, ...]) (len>=2): writes regs[addr+i] (clamped at
 *   256, no wrap on write), sets reg_ptr=addr, write_count++.
 * - send([]) (len==0): no-op.
 * - recv(N): N bytes from regs[reg_ptr..] (wraps at 256); reg_ptr
 *   auto-increments past the read. A SENDRECV therefore reads the
 *   registers selected by its send phase, as on a real I2C device.
 * - recv with reg_ptr==0xFE returns the 4-byte little-endian write_count
 *   (bytes past the 4th read as zero). This observability hook lets test
 *   T-07 prove a failed write was not replayed (count rises by at most 1
 *   across a fault, never 2).
 * - bus_reset zeroes regs, reg_ptr and write_count.
 */
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <hw/i2c.h>

#define BACKEND_REGS_SIZE 256
#define BACKEND_COUNT_ADDR 0xFE

typedef struct {
    unsigned int slave_addr;
    unsigned int speed;
    unsigned char regs[BACKEND_REGS_SIZE];
    unsigned int reg_ptr;
    uint32_t write_count;
} backend_ctx_t;

static int backend_version_info(i2c_libversion_t *version)
{
    if (version == NULL) {
        return -1;
    }
    version->major = 1;
    version->minor = 0;
    version->revision = 0;
    return 0;
}

static void *backend_init(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    backend_ctx_t *ctx = calloc(1, sizeof(*ctx));
    if (ctx != NULL) {
        ctx->slave_addr = 0x50;
        ctx->speed = 100000;
    }
    return ctx;
}

static void backend_fini(void *hdl)
{
    free(hdl);
}

static i2c_status_t backend_send(void *hdl, void *buf, unsigned int len,
                                 unsigned int stop)
{
    (void)stop;
    backend_ctx_t *ctx = hdl;
    unsigned char *bytes = buf;
    unsigned int addr, i;

    if (ctx == NULL || (buf == NULL && len != 0)) {
        return I2C_STATUS_ERROR;
    }
    if (len == 0) {
        return I2C_STATUS_DONE;
    }
    addr = bytes[0];
    ctx->reg_ptr = addr;
    for (i = 1; i < len && addr + i - 1 < BACKEND_REGS_SIZE; i++) {
        ctx->regs[addr + i - 1] = bytes[i];
    }
    if (len >= 2) {
        ctx->write_count++;
    }
    return I2C_STATUS_DONE;
}

static i2c_status_t backend_recv(void *hdl, void *buf, unsigned int len,
                                 unsigned int stop)
{
    (void)stop;
    backend_ctx_t *ctx = hdl;
    unsigned int i;

    if (ctx == NULL || (buf == NULL && len != 0)) {
        return I2C_STATUS_ERROR;
    }
    for (i = 0; i < len; i++) {
        if (ctx->reg_ptr == BACKEND_COUNT_ADDR) {
            ((unsigned char *)buf)[i] = (i < 4) ?
                (unsigned char)(ctx->write_count >> (8 * i)) : 0;
        } else {
            ((unsigned char *)buf)[i] =
                ctx->regs[(ctx->reg_ptr + i) & 0xFF];
        }
    }
    ctx->reg_ptr = (ctx->reg_ptr + len) & 0xFF;
    return I2C_STATUS_DONE;
}

static int backend_abort(void *hdl, int rcvid)
{
    (void)hdl;
    (void)rcvid;
    return 0;
}

static int backend_set_slave_addr(void *hdl, unsigned int addr,
                                  i2c_addrfmt_t fmt)
{
    backend_ctx_t *ctx = hdl;
    (void)fmt;
    if (ctx == NULL) {
        return -1;
    }
    ctx->slave_addr = addr;
    return 0;
}

static int backend_set_bus_speed(void *hdl, unsigned int speed,
                                 unsigned int *ospeed)
{
    backend_ctx_t *ctx = hdl;
    if (ctx == NULL) {
        return -1;
    }
    ctx->speed = speed;
    if (ospeed != NULL) {
        *ospeed = speed;
    }
    return 0;
}

static int backend_driver_info(void *hdl, i2c_driver_info_t *info)
{
    (void)hdl;
    if (info == NULL) {
        return -1;
    }
    info->speed_mode = (unsigned int)(I2C_SPEED_STANDARD | I2C_SPEED_FAST);
    info->addr_mode = (unsigned int)I2C_ADDRFMT_7BIT;
    info->verbosity = 0;
    info->caps = 0; /* plain send/recv path, xfer optional */
    return 0;
}

static int backend_ctl(void *hdl, int cmd, void *msg, int msglen,
                       int *nbytes, int *info)
{
    (void)hdl;
    (void)cmd;
    (void)msg;
    (void)msglen;
    (void)nbytes;
    (void)info;
    return ENOSYS;
}

static int backend_bus_reset(void *hdl)
{
    backend_ctx_t *ctx = hdl;
    if (ctx == NULL) {
        return EIO;
    }
    memset(ctx->regs, 0, sizeof(ctx->regs));
    ctx->reg_ptr = 0;
    ctx->write_count = 0;
    return EOK;
}

static i2c_status_t backend_xfer(void *const hdl, void *const send_buf,
                                 const uint32_t send_len,
                                 void *const recv_buf,
                                 const uint32_t recv_len)
{
    i2c_status_t st;
    st = backend_send(hdl, send_buf, send_len, 0);
    if (st != I2C_STATUS_DONE) {
        return st;
    }
    return backend_recv(hdl, recv_buf, recv_len, 1);
}

/* Entry point required by libi2c-master.a (U i2c_master_getfuncs). */
int i2c_master_getfuncs(i2c_master_funcs_t *funcs, int tabsize)
{
    if (funcs == NULL) {
        return -1;
    }
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, version_info,
                 backend_version_info, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, init, backend_init, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, fini, backend_fini, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, send, backend_send, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, recv, backend_recv, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, abort, backend_abort, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, set_slave_addr,
                 backend_set_slave_addr, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, set_bus_speed,
                 backend_set_bus_speed, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, driver_info, backend_driver_info,
                 tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, ctl, backend_ctl, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, bus_reset, backend_bus_reset,
                 tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, xfer, backend_xfer, tabsize);
    return 0;
}
