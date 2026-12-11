/* DriverTether supervisor: spawn/recovery/init/incident log.
 *
 * One supervisor thread owns the backend child: it spawns it and runs the
 * recovery sequence (respawn -> wait for private path -> re-init list)
 * whenever recovery is triggered. Triggers: the watchdog's hang kill, or
 * any forward that observes the backend gone (ESRCH from devctl, failed
 * open). Recovery retries with backoff until it succeeds or shutdown
 * arrives; client calls stay bounded regardless because anything arriving
 * while not HEALTHY fails fast without touching the backend.
 *
 * There is deliberately NO waitpid tracking of the backend: the
 * libi2c-master framework calls setsid() at startup (measured: the child
 * shows sid=1 pgrp=own-pid while a normally spawned peer keeps its birth
 * session), after which waitpid(specific-pid) returns the pid with status
 * 0 immediately even though the backend runs fine. Death is therefore
 * observed through ESRCH / failed opens instead (mid-traffic deaths still
 * surface within milliseconds, far below A). A best-effort
 * waitpid(-1, WNOHANG) sweep after each recovery drains real zombies.
 */
#include <devctl.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <sys/wait.h>
#include <hw/i2c.h>

#include "tether.h"

extern char **environ;

long long tether_now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000000000LL + (long long)t.tv_nsec;
}

static void sleep_ms(long ms)
{
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

/* Best-effort zombie drain. Never blocks; safe to call any time. */
static void sweep_zombies(void)
{
    for (;;) {
        int st;
        pid_t r = waitpid(-1, &st, WNOHANG);
        if (r <= 0) {
            return;
        }
    }
}

/* Parse "addr=val,addr=val" (base-0 integers, blank-tolerant). */
static int parse_init(tether_rt_t *rt, const char *spec)
{
    const char *p;

    rt->init_n = 0;
    if (spec == NULL || *spec == '\0') {
        return 0;
    }
    p = spec;
    while (*p != '\0') {
        while (*p == ' ' || *p == '\t' || *p == ',') {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        {
            char *e1, *e2;
            unsigned long a = strtoul(p, &e1, 0);
            unsigned long v;
            if (e1 == p || *e1 != '=') {
                return -1;
            }
            v = strtoul(e1 + 1, &e2, 0);
            if (e2 == e1 + 1 || a > 0xFFu || v > 0xFFu) {
                return -1;
            }
            if (rt->init_n >= TETHER_NINIT) {
                return -1;
            }
            rt->init_addr[rt->init_n] = (unsigned char)a;
            rt->init_val[rt->init_n] = (unsigned char)v;
            rt->init_n++;
            p = e2;
        }
    }
    return 0;
}

int sup_init(tether_rt_t *rt, const tether_cfg_t *cfg)
{
    pthread_condattr_t ca;

    memset(rt, 0, sizeof(*rt));
    rt->cfg = cfg;
    snprintf(rt->bepath, sizeof(rt->bepath), "/dev/i2c%d", cfg->backend_u);
    rt->state = ST_STARTING;
    rt->backend_pid = -1;
    if (pthread_mutex_init(&rt->mtx, NULL) != 0) {
        return -1;
    }
    pthread_condattr_init(&ca);
    pthread_condattr_setclock(&ca, CLOCK_MONOTONIC);
    if (pthread_cond_init(&rt->cond, &ca) != 0) {
        pthread_condattr_destroy(&ca);
        pthread_mutex_destroy(&rt->mtx);
        return -1;
    }
    pthread_condattr_destroy(&ca);
    if (parse_init(rt, cfg->init_spec) != 0) {
        fprintf(stderr, "tether-i2c: bad --init spec '%s'\n", cfg->init_spec);
        pthread_cond_destroy(&rt->cond);
        pthread_mutex_destroy(&rt->mtx);
        return -1;
    }
    return 0;
}

/* Append one incident to the ring and to the log file (flushed). */
void sup_log(tether_rt_t *rt, incident_type_t type, int op, long long t0_ns,
             long recovery_ms, int outcome)
{
    const char *log_path;
    incident_t e;

    e.type = type;
    e.op_dcmd = op;
    e.time_ns = t0_ns;
    e.attempt_ms = rt->cfg->attempt_ms;
    e.deadline_ms = rt->cfg->deadline_ms;
    e.recovery_ms = recovery_ms;
    e.outcome = outcome;
    pthread_mutex_lock(&rt->mtx);
    e.seq = rt->inc_seq;
    rt->inc[rt->inc_seq % TETHER_NINC] = e;
    rt->inc_seq++;
    log_path = rt->cfg->log_path;
    pthread_mutex_unlock(&rt->mtx);
    if (log_path != NULL) {
        FILE *f = fopen(log_path, "a");
        if (f != NULL) {
            fprintf(f, "seq=%lu t=%lldms type=%s op=0x%x A=%ldms D=%ldms "
                    "recovery=%ldms outcome=%d\n", e.seq, e.time_ns / 1000000,
                    type == INC_ATTEMPT_TIMEOUT ? "ATTEMPT_TIMEOUT" :
                    "BACKEND_DEATH", (unsigned)op, e.attempt_ms,
                    e.deadline_ms, e.recovery_ms, outcome);
            fclose(f);
        }
    }
}

/* A forward observed the backend gone (ESRCH / failed open). Move
 * HEALTHY -> RECOVERING once per episode and wake the supervisor.
 * Returns the state observed on entry. */
tether_state_t sup_note_backend_gone(tether_rt_t *rt)
{
    tether_state_t prev;

    pthread_mutex_lock(&rt->mtx);
    prev = rt->state;
    if (prev == ST_HEALTHY) {
        rt->state = ST_RECOVERING;
        if (!rt->pend_valid) {
            rt->pend_valid = 1;
            rt->pend_type = INC_BACKEND_DEATH;
            rt->pend_op = 0;
            rt->pend_t0_ns = tether_now_ns();
        }
        printf("tether: backend failure noticed, recovering\n");
        fflush(stdout);
        pthread_cond_broadcast(&rt->cond);
    }
    pthread_mutex_unlock(&rt->mtx);
    return prev;
}

/* Log the pending detection now that recovery finished (or failed). */
static void complete_pending(tether_rt_t *rt, int ok)
{
    pthread_mutex_lock(&rt->mtx);
    if (!rt->pend_valid) {
        pthread_mutex_unlock(&rt->mtx);
        return;
    }
    {
        incident_type_t type = rt->pend_type;
        int op = rt->pend_op;
        long long t0 = rt->pend_t0_ns;
        long dur = (long)((tether_now_ns() - t0) / 1000000);
        rt->pend_valid = 0;
        pthread_mutex_unlock(&rt->mtx);
        sup_log(rt, type, op, t0, dur, ok ? 0 : EIO);
    }
}

static pid_t spawn_backend(tether_rt_t *rt)
{
    char ustr[16];
    char *argv[4];
    pid_t pid = -1;

    snprintf(ustr, sizeof(ustr), "%d", rt->cfg->backend_u);
    argv[0] = (char *)rt->cfg->backend_path;
    argv[1] = (char *)"--u";
    argv[2] = ustr;
    argv[3] = NULL;
    if (posix_spawn(&pid, rt->cfg->backend_path, NULL, NULL, argv, environ)
        != 0) {
        return -1;
    }
    return pid;
}

/* Wait (bounded on failed opens) for the private path to answer. Known
 * limitation: an open against a wedged backend blocks, stalling recovery
 * itself; client calls still fail fast, so the D+J bound is unaffected. */
static int wait_path(tether_rt_t *rt)
{
    int i;

    for (i = 0; i < 100; i++) {
        int fd = open(rt->bepath, O_RDWR);
        if (fd >= 0) {
            close(fd);
            return 0;
        }
        sleep_ms(20);
    }
    return -1;
}

/* Run the --init SEND list against a fresh backend. */
static int run_init(tether_rt_t *rt)
{
    unsigned int i;
    int fd;

    if (rt->init_n == 0) {
        return 0;
    }
    fd = open(rt->bepath, O_RDWR);
    if (fd < 0) {
        return -1;
    }
    for (i = 0; i < rt->init_n; i++) {
        unsigned char buf[sizeof(i2c_send_t) + 2];
        i2c_send_t *h = (i2c_send_t *)buf;
        h->slave.addr = 0x50;
        h->slave.fmt = I2C_ADDRFMT_7BIT;
        h->len = 2;
        h->stop = 1;
        buf[sizeof(*h)] = rt->init_addr[i];
        buf[sizeof(*h) + 1] = rt->init_val[i];
        if (devctl(fd, DCMD_I2C_SEND, buf, sizeof(buf), NULL) != 0) {
            close(fd);
            return -1;
        }
    }
    close(fd);
    return 0;
}

/* Respawn loop. Returns 0 once a backend is up, init-restored and
 * HEALTHY, -1 on shutdown. */
static int do_recovery(tether_rt_t *rt)
{
    long long t0 = tether_now_ns();
    long backoff = 100;

    for (;;) {
        pid_t pid;

        pthread_mutex_lock(&rt->mtx);
        if (rt->stop) {
            pthread_mutex_unlock(&rt->mtx);
            return -1;
        }
        pthread_mutex_unlock(&rt->mtx);
        pid = spawn_backend(rt);
        if (pid > 0) {
            pthread_mutex_lock(&rt->mtx);
            rt->backend_pid = pid;
            pthread_mutex_unlock(&rt->mtx);
            if (wait_path(rt) == 0 && run_init(rt) == 0) {
                long long ms;
                pthread_mutex_lock(&rt->mtx);
                rt->backend_gen++;
                rt->state = ST_HEALTHY;
                pthread_cond_broadcast(&rt->cond);
                pthread_mutex_unlock(&rt->mtx);
                ms = (tether_now_ns() - t0) / 1000000;
                printf("tether: backend pid=%d HEALTHY gen=%u (%lldms)\n",
                       (int)pid, rt->backend_gen, ms);
                fflush(stdout);
                return 0;
            }
            kill(pid, SIGKILL);
            sweep_zombies();
            pthread_mutex_lock(&rt->mtx);
            rt->backend_pid = -1;
            pthread_mutex_unlock(&rt->mtx);
        } else {
            printf("tether: spawn(%s) failed, retrying\n",
                   rt->cfg->backend_path);
            fflush(stdout);
        }
        sleep_ms(backoff);
        if (backoff < 1000) {
            backoff *= 2;
        }
    }
}

static void *sup_thread(void *arg)
{
    tether_rt_t *rt = arg;

    pthread_mutex_lock(&rt->mtx);
    for (;;) {
        while (!rt->stop && rt->state == ST_HEALTHY) {
            pthread_cond_wait(&rt->cond, &rt->mtx);
        }
        if (rt->stop) {
            pthread_mutex_unlock(&rt->mtx);
            return NULL;
        }
        /* STARTING or RECOVERING: recover without holding the mutex. */
        pthread_mutex_unlock(&rt->mtx);
        complete_pending(rt, do_recovery(rt) == 0);
        sweep_zombies();
        pthread_mutex_lock(&rt->mtx);
    }
}

int sup_start(tether_rt_t *rt)
{
    if (rt->cfg->log_path != NULL) {
        FILE *f = fopen(rt->cfg->log_path, "w");
        if (f != NULL) {
            fprintf(f, "# tether-i2c incidents (CLOCK_MONOTONIC ms)\n");
            fclose(f);
        }
    }
    if (pthread_create(&rt->sup_thr, NULL, sup_thread, rt) != 0) {
        return -1;
    }
    if (pthread_create(&rt->watch_thr, NULL, watch_thread, rt) != 0) {
        pthread_mutex_lock(&rt->mtx);
        rt->stop = 1;
        pthread_mutex_unlock(&rt->mtx);
        pthread_join(rt->sup_thr, NULL);
        return -1;
    }
    return 0;
}

void sup_stop(tether_rt_t *rt)
{
    pid_t pid;

    pthread_mutex_lock(&rt->mtx);
    rt->stop = 1;
    rt->state = ST_STOPPING;
    pid = rt->backend_pid;
    pthread_cond_broadcast(&rt->cond);
    pthread_mutex_unlock(&rt->mtx);
    /* Unblock pool forwards waiting on the backend. */
    if (pid > 0) {
        kill(pid, SIGKILL);
    }
    pthread_join(rt->sup_thr, NULL);
    pthread_join(rt->watch_thr, NULL);
    /* Stop anything respawned in the shutdown race; process exit reaps
     * stragglers via init. */
    pthread_mutex_lock(&rt->mtx);
    pid = rt->backend_pid;
    rt->backend_pid = -1;
    pthread_mutex_unlock(&rt->mtx);
    if (pid > 0) {
        kill(pid, SIGKILL);
    }
    sweep_zombies();
}
