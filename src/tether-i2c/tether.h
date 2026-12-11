/* DriverTether proxy: shared definitions.
 *
 * Verified grounding (Day 1, see docs/day1-findings.md and spikes/):
 * - hw/i2c.h client + driver interface; i2c_send_t 16B, i2c_sendrecv_t 20B.
 * - Proxy owns the public name with _RESMGR_FLAG_BEFORE (spikes/s2_rm).
 * - TimerTimeout does NOT bound RM forwards (unblock-ack pends); the bound
 *   is enforced by killing a hung backend (spikes/s3_timeout).
 * - Fixed thread pool wiring (spikes/s5_pool); spawn/kill as root
 *   (spikes/s4_proclife). waitpid does NOT track the backend (it calls
 *   setsid(); death is observed via ESRCH / failed opens instead).
 * - Reply shape: raw MsgReplyv [16B header][data] mimicking libi2c-master
 *   (measured with devctlv probes during A1; see reply_i2c in main.c).
 */
#ifndef TETHER_H_INCLUDED
#define TETHER_H_INCLUDED

#include <errno.h>
#include <pthread.h>
#include <stddef.h>
#include <sys/types.h> /* pid_t */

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

/* M3 runtime sizes. Fixed pool (S5: pool never grew; a wedged backend
 * would exhaust a growing pool, so low = high = max). */
#define TETHER_POOL_SIZE 8
#define TETHER_NSLOT 64 /* in-flight table, well above pool size */
#define TETHER_NINC 256 /* incident ring */
#define TETHER_NINIT 64 /* max --init addr=val pairs */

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
    const char *backend_path; /* backend-i2c binary to spawn (required) */
    long attempt_ms; /* A, per-attempt deadline, default 100 */
    long deadline_ms; /* D, total per-call budget, default 500 */
    policy_t policy; /* default failfast; replay re-forwards idempotent reads */
    const char *log_path; /* incident log file (truncated at startup) */
    const char *init_spec; /* reinit list "addr=val,..." (base-0 ints) */
} tether_cfg_t;

/* Supervisor state machine. */
typedef enum {
    ST_STARTING = 0,
    ST_HEALTHY,
    ST_RECOVERING,
    ST_STOPPING
} tether_state_t;

/* One in-flight forward attempt, watched for the per-attempt deadline A.
 * gen pins the slot to a backend generation so a respawn never lets an
 * old slot kill the new backend. */
typedef struct {
    int in_use;
    int op_dcmd;
    long long start_ns; /* CLOCK_MONOTONIC */
    unsigned int gen;
} inflight_slot_t;

typedef enum {
    INC_ATTEMPT_TIMEOUT = 0,
    INC_BACKEND_DEATH
} incident_type_t;

typedef struct {
    unsigned long seq;
    long long time_ns; /* detection time, CLOCK_MONOTONIC */
    incident_type_t type;
    int op_dcmd; /* 0 when no single op applies (death) */
    long attempt_ms; /* A in force */
    long deadline_ms; /* D in force */
    long recovery_ms; /* detection -> HEALTHY, -1 if never completed */
    int outcome; /* 0 = recovered, else errno */
} incident_t;

/* Shared proxy runtime (sup.c owns the threads). The state mutex is never
 * held across a blocking forward; pool threads touch it only briefly. */
typedef struct {
    const tether_cfg_t *cfg;
    char bepath[64]; /* /dev/i2cN */
    pthread_mutex_t mtx;
    pthread_cond_t cond; /* CLOCK_MONOTONIC; state/slot/stop changes */
    tether_state_t state;
    int stop;
    pid_t backend_pid; /* -1 while no child runs */
    unsigned int backend_gen; /* bumped on each successful respawn */
    inflight_slot_t slots[TETHER_NSLOT];
    incident_t inc[TETHER_NINC];
    unsigned long inc_seq;
    /* Pending incident: detected at kill/death, logged with its recovery
     * duration once HEALTHY returns (one entry per recovery episode). */
    int pend_valid;
    incident_type_t pend_type;
    int pend_op;
    long long pend_t0_ns;
    unsigned char init_addr[TETHER_NINIT];
    unsigned char init_val[TETHER_NINIT];
    unsigned int init_n;
    pthread_t sup_thr;
    pthread_t watch_thr;
} tether_rt_t;

/* CLOCK_MONOTONIC timestamp in nanoseconds (sup.c). */
long long tether_now_ns(void);

/* Supervisor + recovery + init + incident log (sup.c). Death is
 * observed through ESRCH / failed opens (no waitpid: the backend calls
 * setsid(), after which waitpid reports it exited while it runs). */
int sup_init(tether_rt_t *rt, const tether_cfg_t *cfg);
int sup_start(tether_rt_t *rt);
void sup_stop(tether_rt_t *rt);
void sup_log(tether_rt_t *rt, incident_type_t type, int op, long long t0_ns,
             long recovery_ms, int outcome);
tether_state_t sup_note_backend_gone(tether_rt_t *rt);

/* Watchdog + in-flight table (watch.c). slot_acquire returns a slot index,
 * or -1 (stopping), -2 (backend not healthy), -3 (table full). */
int slot_acquire(tether_rt_t *rt, int op_dcmd);
void slot_release(tether_rt_t *rt, int slot);
void *watch_thread(void *arg);

#endif /* TETHER_H_INCLUDED */
