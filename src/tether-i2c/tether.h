/* DriverTether proxy: shared definitions.
 *
 * Verified grounding (Day 1, see docs/day1-findings.md and spikes/):
 * - hw/i2c.h client + driver interface; i2c_send_t 16B, i2c_sendrecv_t 20B.
 * - devctl data replies: [16B struct _io_devctl_reply][payload], one
 *   _RESMGR_PTR part (spikes/s2_rm).
 * - Proxy owns the public name with _RESMGR_FLAG_BEFORE (spikes/s2_rm).
 * - TimerTimeout does NOT bound RM forwards (unblock-ack pends); the bound
 *   is enforced by killing a hung backend (spikes/s3_timeout).
 */
#ifndef TETHER_H_INCLUDED
#define TETHER_H_INCLUDED

#include <errno.h>
#include <stddef.h>

/*
 * Client-visible errors. All are real SDK errno constants (errno.h):
 *   ETIMEDOUT=260  attempt exceeded A (or total budget D exceeded)
 *   EAGAIN=11      backend is RECOVERING, retry (failfast policy)
 *   EIO=5          backend failed (recovery impossible)
 *   EINVAL=22      invalid client parameters (lengths, pointers, sizes)
 *   ENOTTY=25      unsupported devctl (via iofunc_devctl_default)
 * Internal only (never returned to clients under a documented policy):
 *   ESRCH=3 from a forward means "backend gone" (Day 1: connect-after-death
 *   returns ESRCH; death unblocks stuck forwards the same way).
 */
#define TE_TIMEOUT ETIMEDOUT
#define TE_RECOVERING EAGAIN
#define TE_FAILED EIO

/* Transfer caps (defensive; I2C payloads here are small). */
#define TETHER_MAX_NBYTES 4096u /* max total client devctl buffer */
#define TETHER_MAX_PAYLOAD 2048u /* max single send/recv payload */
#define TETHER_RCV_SIZE 8192u /* resmgr msg_max_size: 16 + MAX_NBYTES + room */

/* Forwarding primitives (fwd.c). They validate first and never crash on
 * hostile input; they return EOK or an errno (TE_* / EINVAL / ESRCH / ...).
 * fwd_sendrecv() forwards IN PLACE: rx bytes land at data+20 on success. */
int fwd_send(int befd, unsigned char *data, size_t nbytes);
int fwd_sendrecv(int befd, unsigned char *data, size_t nbytes);

/* Proxy runtime configuration (see --help in main.c). */
typedef enum {
    POLICY_FAILFAST = 0,
    POLICY_REPLAY = 1
} policy_t;

typedef struct {
    const char *public_path; /* default /dev/i2c0 */
    int backend_u; /* private device number, default 1 -> /dev/i2c1 */
    const char *backend_path; /* backend-i2c binary for spawn (M3) */
    long attempt_ms; /* A, per-attempt deadline, default 100 */
    long deadline_ms; /* D, total per-call budget, default 500 */
    policy_t policy; /* default failfast */
    const char *log_path; /* incident log file (M3) */
    const char *init_spec; /* reinit transaction list (M3) */
} tether_cfg_t;

#endif /* TETHER_H_INCLUDED */
