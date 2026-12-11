/* DriverTether watchdog: per-attempt deadline A over the in-flight table.
 *
 * One thread sleeps (CLOCK_MONOTONIC condvar) until the earliest attempt
 * deadline. When an attempt older than A is still in flight against the
 * current backend generation, the backend is declared hung: the watchdog
 * flips the state to RECOVERING and SIGKILLs it. The kill unblocks stuck
 * forwards with ESRCH (S3-proven); the supervisor reaps and respawns.
 * Slots pin their backend generation, so an old slot can never kill a
 * freshly respawned backend.
 */
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>

#include <sys/types.h>

#include "tether.h"

int slot_acquire(tether_rt_t *rt, int op_dcmd)
{
    unsigned int i;

    pthread_mutex_lock(&rt->mtx);
    if (rt->stop) {
        pthread_mutex_unlock(&rt->mtx);
        return -1;
    }
    if (rt->state != ST_HEALTHY) {
        pthread_mutex_unlock(&rt->mtx);
        return -2;
    }
    for (i = 0; i < TETHER_NSLOT; i++) {
        if (!rt->slots[i].in_use) {
            rt->slots[i].in_use = 1;
            rt->slots[i].op_dcmd = op_dcmd;
            rt->slots[i].start_ns = tether_now_ns();
            rt->slots[i].gen = rt->backend_gen;
            pthread_cond_broadcast(&rt->cond);
            pthread_mutex_unlock(&rt->mtx);
            return (int)i;
        }
    }
    pthread_mutex_unlock(&rt->mtx);
    return -3;
}

void slot_release(tether_rt_t *rt, int slot)
{
    if (slot < 0 || slot >= (int)TETHER_NSLOT) {
        return;
    }
    pthread_mutex_lock(&rt->mtx);
    rt->slots[slot].in_use = 0;
    pthread_cond_broadcast(&rt->cond);
    pthread_mutex_unlock(&rt->mtx);
}

void *watch_thread(void *arg)
{
    tether_rt_t *rt = arg;

    pthread_mutex_lock(&rt->mtx);
    for (;;) {
        long long now = tether_now_ns();
        long long a_ns = rt->cfg->attempt_ms * 1000000LL;
        long long wake_ns = now + 100 * 1000000LL; /* idle recheck */
        unsigned int i;
        int victim_op = 0;
        int found = 0;
        struct timespec ts;

        if (rt->stop) {
            pthread_mutex_unlock(&rt->mtx);
            return NULL;
        }
        for (i = 0; i < TETHER_NSLOT; i++) {
            if (rt->slots[i].in_use && rt->slots[i].gen == rt->backend_gen) {
                long long dl = rt->slots[i].start_ns + a_ns;
                if (dl < wake_ns) {
                    wake_ns = dl;
                }
            }
        }
        ts.tv_sec = (time_t)(wake_ns / 1000000000LL);
        ts.tv_nsec = (long)(wake_ns % 1000000000LL);
        pthread_cond_timedwait(&rt->cond, &rt->mtx, &ts);
        if (rt->stop) {
            pthread_mutex_unlock(&rt->mtx);
            return NULL;
        }
        now = tether_now_ns();
        for (i = 0; i < TETHER_NSLOT; i++) {
            if (rt->slots[i].in_use &&
                rt->slots[i].gen == rt->backend_gen &&
                now - rt->slots[i].start_ns > a_ns) {
                victim_op = rt->slots[i].op_dcmd;
                found = 1;
                break;
            }
        }
        if (found && rt->state == ST_HEALTHY && rt->backend_pid > 0) {
            pid_t victim = rt->backend_pid;
            long long age_ms = (now - rt->slots[i].start_ns) / 1000000;
            rt->state = ST_RECOVERING;
            if (!rt->pend_valid) {
                rt->pend_valid = 1;
                rt->pend_type = INC_ATTEMPT_TIMEOUT;
                rt->pend_op = victim_op;
                rt->pend_t0_ns = now;
            }
            printf("tether: watchdog: attempt age %lldms > A=%ldms, "
                   "killing backend pid=%d\n", age_ms, rt->cfg->attempt_ms,
                   (int)victim);
            fflush(stdout);
            pthread_mutex_unlock(&rt->mtx);
            kill(victim, SIGKILL);
            pthread_mutex_lock(&rt->mtx);
        }
    }
}
