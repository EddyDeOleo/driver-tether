/* S4 supervisor: spawn/waitpid/kill/stop/respawn experiments (V-7).
 *
 * Usage: s4_supervisor <child_path> <kill|stop|respawn> [N]
 * - kill:    spawn, SIGKILL, thread waitpid latency + exit status.
 * - stop:    spawn, SIGSTOP (waitpid/WNOHANG must NOT report), then SIGKILL
 *            the stopped child, latency + status.
 * - respawn: N cycles (default 100) of spawn/kill/reap, per-cycle ns.
 * A waiter thread blocks in waitpid(pid, &status, 0) and records when the
 * status arrives; main never reaps (except WNOHANG probes while alive).
 *
 * API grounding: posix_spawn: spawn.h:69; waitpid/WNOHANG/WUNTRACED:
 * sys/wait.h:104,52-53; SIGKILL/SIGSTOP: signal.h:100,116.
 */
#include <errno.h>
#include <inttypes.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <spawn.h>
#include <sys/wait.h>

extern char **environ;

static volatile int g_reaped = 0;
static int g_status = 0;
static int64_t g_reap_ns = 0;

static int64_t now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000000000LL + (int64_t)t.tv_nsec;
}

struct waiter_arg {
    pid_t pid;
};

static void *waiter(void *arg)
{
    struct waiter_arg *wa = arg;
    pid_t r = waitpid(wa->pid, &g_status, 0);
    g_reap_ns = now_ns();
    g_reaped = 1;
    if (r != wa->pid) {
        printf("waiter: waitpid returned %d errno=%d(%s)\n", (int)r, errno,
               strerror(errno));
    }
    return NULL;
}

static void print_status(const char *tag, int status)
{
    printf("%s status=0x%x", tag, (unsigned)status);
    if (WIFEXITED(status)) {
        printf(" EXITED(%d)", WEXITSTATUS(status));
    }
    if (WIFSIGNALED(status)) {
        printf(" SIGNALED(%d)", WTERMSIG(status));
    }
#ifdef WIFSTOPPED
    if (WIFSTOPPED(status)) {
        printf(" STOPPED(%d)", WSTOPSIG(status));
    }
#endif
    printf("\n");
}

static pid_t spawn_child(const char *path)
{
    pid_t pid = -1;
    char *const argv[] = { (char *)path, NULL };
    int rc = posix_spawn(&pid, path, NULL, NULL, argv, environ);
    if (rc != 0) {
        printf("posix_spawn FAILED rc=%d(%s)\n", rc, strerror(rc));
        return -1;
    }
    return pid;
}

static int phase_kill(const char *path)
{
    pid_t pid = spawn_child(path);
    struct waiter_arg wa;
    pthread_t th;
    int64_t t0, t1;

    if (pid < 0) {
        return 1;
    }
    printf("spawned pid=%d\n", (int)pid);
    sleep(1); /* let it settle */
    wa.pid = pid;
    g_reaped = 0;
    if (pthread_create(&th, NULL, waiter, &wa) != 0) {
        printf("pthread_create FAILED\n");
        return 1;
    }
    t0 = now_ns();
    if (kill(pid, SIGKILL) != 0) {
        printf("kill KILL FAILED: %s\n", strerror(errno));
        return 1;
    }
    if (pthread_join(th, NULL) != 0) {
        printf("join FAILED\n");
        return 1;
    }
    t1 = now_ns();
    printf("SIGKILL->reaped: join_latency_ns=%" PRId64 " waiter_latency_ns=%" PRId64 "\n",
           t1 - t0, g_reap_ns - t0);
    print_status("child", g_status);
    if (!(WIFSIGNALED(g_status) && WTERMSIG(g_status) == SIGKILL)) {
        printf("UNEXPECTED exit status (wanted SIGNALED(SIGKILL))\n");
        return 1;
    }
    printf("PHASE_KILL_OK\n");
    return 0;
}

static int phase_stop(const char *path)
{
    pid_t pid = spawn_child(path);
    struct waiter_arg wa;
    pthread_t th;
    int64_t t0, t1;
    int st, r;

    if (pid < 0) {
        return 1;
    }
    printf("spawned pid=%d\n", (int)pid);
    sleep(1);
    wa.pid = pid;
    g_reaped = 0;
    if (pthread_create(&th, NULL, waiter, &wa) != 0) {
        printf("pthread_create FAILED\n");
        return 1;
    }
    if (kill(pid, SIGSTOP) != 0) {
        printf("kill STOP FAILED: %s\n", strerror(errno));
        return 1;
    }
    printf("SIGSTOP sent; sleeping 2s while stopped...\n");
    sleep(2);
    if (g_reaped) {
        printf("FAIL: waiter returned while child merely STOPPED\n");
        return 1;
    }
    r = waitpid(pid, &st, WNOHANG);
    printf("WNOHANG while stopped: returned=%d (expect 0)\n", r);
    if (r != 0) {
        printf("FAIL: WNOHANG reported status for a stopped child\n");
        return 1;
    }
    printf("child alive-but-stopped confirmed (reaper silent, WNOHANG=0)\n");
    t0 = now_ns();
    if (kill(pid, SIGKILL) != 0) {
        printf("kill KILL-on-stopped FAILED: %s\n", strerror(errno));
        return 1;
    }
    if (pthread_join(th, NULL) != 0) {
        printf("join FAILED\n");
        return 1;
    }
    t1 = now_ns();
    printf("SIGKILL-on-stopped->reaped: join_latency_ns=%" PRId64 "\n",
           t1 - t0);
    print_status("child", g_status);
    if (!(WIFSIGNALED(g_status) && WTERMSIG(g_status) == SIGKILL)) {
        printf("UNEXPECTED exit status (wanted SIGNALED(SIGKILL))\n");
        return 1;
    }
    printf("PHASE_STOP_OK\n");
    return 0;
}

static int cmp_i64(const void *a, const void *b)
{
    int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
    return (x > y) - (x < y);
}

static int phase_respawn(const char *path, int n)
{
    int64_t *cyc = calloc((size_t)n, sizeof(*cyc));
    int i;

    if (cyc == NULL) {
        printf("calloc FAILED\n");
        return 1;
    }
    for (i = 0; i < n; i++) {
        pid_t pid;
        struct waiter_arg wa;
        pthread_t th;
        int64_t t0 = now_ns();
        g_reaped = 0;
        pid = spawn_child(path);
        if (pid < 0) {
            free(cyc);
            return 1;
        }
        wa.pid = pid;
        if (pthread_create(&th, NULL, waiter, &wa) != 0) {
            printf("cycle %d: create FAILED\n", i);
            free(cyc);
            return 1;
        }
        if (kill(pid, SIGKILL) != 0) {
            printf("cycle %d: kill FAILED: %s\n", i, strerror(errno));
            free(cyc);
            return 1;
        }
        if (pthread_join(th, NULL) != 0) {
            printf("cycle %d: join FAILED\n", i);
            free(cyc);
            return 1;
        }
        cyc[i] = now_ns() - t0;
        if (!(WIFSIGNALED(g_status) && WTERMSIG(g_status) == SIGKILL)) {
            printf("cycle %d: UNEXPECTED status 0x%x\n", i,
                   (unsigned)g_status);
            free(cyc);
            return 1;
        }
        printf("cycle=%d pid=%d ns=%" PRId64 "\n", i, (int)pid, cyc[i]);
    }
    qsort(cyc, (size_t)n, sizeof(*cyc), cmp_i64);
    printf("RESPAWN n=%d min=%" PRId64 " p50=%" PRId64 " max=%" PRId64 "\n", n,
           cyc[0], cyc[n / 2], cyc[n - 1]);
    free(cyc);
    printf("PHASE_RESPAWN_OK\n");
    return 0;
}

int main(int argc, char *argv[])
{
    const char *mode;

    if (argc < 3) {
        fprintf(stderr, "usage: %s <child_path> <kill|stop|respawn> [N]\n",
                argv[0]);
        return 2;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    printf("supervisor pid=%d uid=%d euid=%d\n", (int)getpid(),
           (int)getuid(), (int)geteuid());
    mode = argv[2];
    if (strcmp(mode, "kill") == 0) {
        return phase_kill(argv[1]);
    }
    if (strcmp(mode, "stop") == 0) {
        return phase_stop(argv[1]);
    }
    if (strcmp(mode, "respawn") == 0) {
        int n = (argc > 3) ? atoi(argv[3]) : 100;
        if (n < 1) {
            n = 100;
        }
        return phase_respawn(argv[1], n);
    }
    fprintf(stderr, "bad mode\n");
    return 2;
}
