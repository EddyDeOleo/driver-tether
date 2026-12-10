/* S3 fallback test (item 5): can pthread_cancel rescue a thread blocked
 * in devctl()/MsgSend() to a hung server?
 * Usage: s3_cancel rm [path] | s3_cancel raw [info_path]
 * Worker thread performs the blocking call; main sleeps 1s, cancels it,
 * joins it, and reports. "raw" runs a second round to prove reuse.
 */
#include <devctl.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <sys/neutrino.h>

#include "s3_proto.h"

static const char *g_path = "/dev/spike/s3hung";
static const char *g_info = "/tmp/s3hung.info";
static int g_is_raw = 0;

static int64_t now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000000000LL + (int64_t)t.tv_nsec;
}

static void *worker(void *arg)
{
    (void)arg;
    if (g_is_raw) {
        FILE *info = fopen(g_info, "r");
        int pid, chid, coid;
        unsigned char smsg[8], rmsg[8];
        long rc;
        if (info == NULL) {
            printf("worker: fopen info FAILED\n");
            return (void *)(intptr_t)-1;
        }
        if (fscanf(info, "%d %d", &pid, &chid) != 2) {
            printf("worker: parse info FAILED\n");
            fclose(info);
            return (void *)(intptr_t)-1;
        }
        fclose(info);
        coid = ConnectAttach(ND_LOCAL_NODE, pid, chid, 0, 0);
        if (coid < 0) {
            printf("worker: connect FAILED: %s\n", strerror(errno));
            return (void *)(intptr_t)-1;
        }
        memset(smsg, 0xC8, sizeof(smsg));
        printf("worker: MsgSend...\n");
        rc = MsgSend(coid, smsg, sizeof(smsg), rmsg, sizeof(rmsg));
        printf("worker: MsgSend returned rc=%ld errno=%d(%s) (UNEXPECTED)\n",
               rc, errno, strerror(errno));
        return (void *)(intptr_t)rc;
    } else {
        int fd = open(g_path, O_RDWR);
        int rc;
        if (fd < 0) {
            printf("worker: open FAILED: %s\n", strerror(errno));
            return (void *)(intptr_t)-1;
        }
        printf("worker: devctl(HANG)...\n");
        rc = devctl(fd, S3_DCMD_HANG, NULL, 0, NULL);
        printf("worker: devctl returned rc=%d (UNEXPECTED)\n", rc);
        return (void *)(intptr_t)rc;
    }
}

int main(int argc, char *argv[])
{
    int rounds, r;

    if (argc > 1 && strcmp(argv[1], "raw") == 0) {
        g_is_raw = 1;
        if (argc > 2) {
            g_info = argv[2];
        }
        rounds = 2; /* cancel + reuse */
    } else {
        if (argc > 2) {
            g_path = argv[2];
        }
        rounds = 1;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    for (r = 0; r < rounds; r++) {
        pthread_t th;
        void *res = NULL;
        int64_t t0, t1;
        if (pthread_create(&th, NULL, worker, NULL) != 0) {
            printf("round %d: create FAILED\n", r);
            return 1;
        }
        sleep(1); /* let the worker block */
        t0 = now_ns();
        printf("round %d: cancelling...\n", r);
        if (pthread_cancel(th) != 0) {
            printf("round %d: cancel FAILED: %s\n", r, strerror(errno));
            return 1;
        }
        if (pthread_join(th, &res) != 0) {
            printf("round %d: join FAILED: %s\n", r, strerror(errno));
            return 1;
        }
        t1 = now_ns();
        printf("round %d: joined in %" PRId64 " ns, res==CANCELED: %s\n", r,
               t1 - t0, res == PTHREAD_CANCELED ? "YES" : "NO");
    }
    printf("CANCELDONE\n");
    return 0;
}
