/* Codelab step 4: MsgSend client with a TimerTimeout on a raw channel.
 *
 * Usage: timeout_client [info_path] [iterations=10] [timeout_ms=200]
 * Re-arms the timer before EVERY send (one-shot semantics), measures
 * elapsed with CLOCK_MONOTONIC, prints a SUMMARY of (elapsed - D).
 *
 * API grounding (sys/neutrino.h): ConnectAttach :739, MsgSend :759,
 * TimerTimeout :908, _NTO_TIMEOUT_SEND/_NTO_TIMEOUT_REPLY :122-123.
 * SIGEV_UNBLOCK: sys/siginfo.h:69.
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

static int cmp_i64(const void *a, const void *b)
{
    int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
    return (x > y) - (x < y);
}

int main(int argc, char *argv[])
{
    const char *info_path = "/tmp/cl-hung.info";
    int iters = 10;
    int timeout_ms = 200;
    FILE *info;
    int srv_pid, srv_chid, coid;
    struct sigevent ev;
    _Uint64t ntime;
    int64_t *over;
    int i, n_timeout = 0, n_other = 0;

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
    setvbuf(stdout, NULL, _IOLBF, 0);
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
    coid = ConnectAttach(ND_LOCAL_NODE, srv_pid, srv_chid, 0, 0);
    if (coid < 0) {
        printf("ConnectAttach FAILED: %s\n", strerror(errno));
        return 1;
    }
    memset(&ev, 0, sizeof(ev));
    ev.sigev_notify = SIGEV_UNBLOCK;
    ntime = (unsigned long long)timeout_ms * 1000000ULL;
    if (TimerTimeout(CLOCK_MONOTONIC,
                     _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, &ev, &ntime,
                     NULL) != 0) {
        printf("TimerTimeout FAILED: %s\n", strerror(errno));
        return 1;
    }
    printf("timer armed: D=%d ms, %d iterations\n", timeout_ms, iters);
    over = calloc((size_t)iters, sizeof(*over));
    if (over == NULL) {
        printf("calloc FAILED\n");
        return 1;
    }
    for (i = 0; i < iters; i++) {
        struct timespec t0, t1;
        unsigned char smsg[8], rmsg[8];
        long rc;
        int e;

        /* Re-arm every time: the timer is one-shot. */
        TimerTimeout(CLOCK_MONOTONIC,
                     _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, &ev, &ntime,
                     NULL);
        memset(smsg, i & 0xFF, sizeof(smsg));
        clock_gettime(CLOCK_MONOTONIC, &t0);
        rc = MsgSend(coid, smsg, sizeof(smsg), rmsg, sizeof(rmsg));
        e = errno;
        clock_gettime(CLOCK_MONOTONIC, &t1);
        over[i] = (int64_t)(t1.tv_sec - t0.tv_sec) * 1000000000LL +
                  (int64_t)(t1.tv_nsec - t0.tv_nsec) -
                  (int64_t)timeout_ms * 1000000LL;
        if (rc == -1 && e == ETIMEDOUT) {
            n_timeout++;
        } else {
            n_other++;
        }
        printf("it=%d rc=%ld errno=%d(%s) over_ns=%" PRId64 "\n", i, rc,
               e, strerror(e), over[i]);
    }
    qsort(over, (size_t)iters, sizeof(*over), cmp_i64);
    printf("SUMMARY n=%d D_ms=%d timeouts=%d other=%d "
           "over_ns min=%" PRId64 " p50=%" PRId64 " max=%" PRId64 "\n",
           iters, timeout_ms, n_timeout, n_other, over[0],
           over[iters / 2], over[iters - 1]);
    free(over);
    ConnectDetach(coid);
    return 0;
}
