/* S3 timing client: MsgSend to the hung server with a TimerTimeout.
 *
 * Usage: s3_client [info_path] [iterations=60] [timeout_ms=200]
 * Arms TimerTimeout(SEND|REPLY, SIGEV_UNBLOCK) before each send, measures
 * elapsed with CLOCK_MONOTONIC, prints per-iteration + min/p50/p99/max of
 * (elapsed - D). Tries CLOCK_MONOTONIC first, falls back to CLOCK_REALTIME
 * for the TimerTimeout clock if the kernel rejects MONOTONIC.
 * Extra: after the main loop, 2 iterations WITHOUT re-arming, to probe
 * whether the timeout persists (see README).
 *
 * API grounding (sys/neutrino.h): TimerTimeout :908, _NTO_TIMEOUT_SEND/
 * _NTO_TIMEOUT_REPLY :122-123, ND_LOCAL_NODE :1025, ConnectAttach :739,
 * MsgSend :759. SIGEV_UNBLOCK: sys/siginfo.h:69.
 */
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <sys/neutrino.h>

static int64_t ts_diff_ns(const struct timespec *a, const struct timespec *b)
{
    return (int64_t)(b->tv_sec - a->tv_sec) * 1000000000LL +
           (int64_t)(b->tv_nsec - a->tv_nsec);
}

static int cmp_i64(const void *a, const void *b)
{
    int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
    return (x > y) - (x < y);
}

int main(int argc, char *argv[])
{
    const char *info_path = "/tmp/s3hung.info";
    int iters = 60;
    int timeout_ms = 200;
    FILE *info;
    int srv_pid, srv_chid, coid;
    struct timespec res;
    struct sigevent ev;
    _Uint64t ntime;
    clockid_t tclock = CLOCK_MONOTONIC;
    const char *tclock_name = "MONOTONIC";
    int64_t *over;
    int i, n_timeout = 0, n_other = 0, first_errno = 0;

    if (argc > 1) {
        info_path = argv[1];
    }
    if (argc > 2) {
        iters = atoi(argv[2]);
    }
    if (argc > 3) {
        timeout_ms = atoi(argv[3]);
    }
    if (iters < 1 || iters > 10000 || timeout_ms < 1) {
        fprintf(stderr, "bad args\n");
        return 2;
    }
    setvbuf(stdout, NULL, _IOLBF, 0); /* line-buffered: logs survive slay */
    if (clock_getres(CLOCK_MONOTONIC, &res) == 0) {
        printf("clock_getres(MONOTONIC) = %ld.%09ld s\n", (long)res.tv_sec,
               res.tv_nsec);
    } else {
        printf("clock_getres(MONOTONIC) FAILED: %s\n", strerror(errno));
    }
    info = fopen(info_path, "r");
    if (info == NULL) {
        printf("fopen(%s) FAILED: %s\n", info_path, strerror(errno));
        return 1;
    }
    if (fscanf(info, "%d %d", &srv_pid, &srv_chid) != 2) {
        printf("parse %s FAILED\n", info_path);
        fclose(info);
        return 1;
    }
    fclose(info);
    printf("server pid=%d chid=%d\n", srv_pid, srv_chid);
    coid = ConnectAttach(ND_LOCAL_NODE, srv_pid, srv_chid, 0, 0);
    if (coid < 0) {
        printf("ConnectAttach FAILED: %s\n", strerror(errno));
        return 1;
    }
    memset(&ev, 0, sizeof(ev));
    ev.sigev_notify = SIGEV_UNBLOCK;
    ntime = (unsigned long long)timeout_ms * 1000000ULL;
    if (TimerTimeout(tclock, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, &ev,
                     &ntime, NULL) != 0) {
        printf("TimerTimeout(MONOTONIC) FAILED: %s; trying REALTIME\n",
               strerror(errno));
        tclock = CLOCK_REALTIME;
        tclock_name = "REALTIME";
        if (TimerTimeout(tclock, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, &ev,
                         &ntime, NULL) != 0) {
            printf("TimerTimeout(REALTIME) FAILED: %s\n", strerror(errno));
            return 1;
        }
    }
    printf("TimerTimeout clock=%s D=%d ms states=SEND|REPLY\n", tclock_name,
           timeout_ms);
    over = calloc((size_t)iters, sizeof(*over));
    if (over == NULL) {
        printf("calloc FAILED\n");
        return 1;
    }
    for (i = 0; i < iters; i++) {
        struct timespec t0, t1;
        unsigned char smsg[8], rmsg[8];
        long rc;
        int e, ttrc;
        /* NOTE: re-arm rc is LOGGED, not fatal: re-arming an armed timer
         * returns nonzero (observed rc=1, errno=0). */
        ttrc = TimerTimeout(tclock, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY,
                            &ev, &ntime, NULL);
        memset(smsg, i & 0xFF, sizeof(smsg));
        clock_gettime(CLOCK_MONOTONIC, &t0);
        rc = MsgSend(coid, smsg, sizeof(smsg), rmsg, sizeof(rmsg));
        e = errno;
        clock_gettime(CLOCK_MONOTONIC, &t1);
        over[i] = ts_diff_ns(&t0, &t1) - (int64_t)timeout_ms * 1000000LL;
        if (rc == -1 && e == ETIMEDOUT) {
            n_timeout++;
        } else {
            if (first_errno == 0) {
                first_errno = e;
            }
            n_other++;
        }
        printf("it=%d ttrc=%d rc=%ld errno=%d(%s) elapsed_over_ns=%" PRId64 "\n",
               i, ttrc, rc, e, strerror(e), over[i]);
    }
    /* NOTE: a no-re-arm persistence probe was tried and the send HUNG
     * (proving one-shot semantics), so it was removed; every send above
     * re-arms. See README. */
    qsort(over, (size_t)iters, sizeof(*over), cmp_i64);
    printf("SUMMARY n=%d D_ms=%d timeouts=%d other=%d(first_errno=%d) "
           "over_ns min=%" PRId64 " p50=%" PRId64 " p99=%" PRId64 " max=%" PRId64 "\n",
           iters, timeout_ms, n_timeout, n_other, first_errno, over[0],
           over[iters / 2], over[(iters * 99) / 100], over[iters - 1]);
    free(over);
    ConnectDetach(coid);
    return 0;
}
