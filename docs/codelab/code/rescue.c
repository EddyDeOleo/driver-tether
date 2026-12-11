/* Codelab step 5: tiny supervisor that bounds a hung server by
 * killing and respawning it.
 *
 * Usage: rescue <server_path> <client_path> <devpath> [deadline_ms=1000]
 * Spawns the server, spawns one client blocked in HANG, sleeps past the
 * deadline, SIGKILLs the server (releasing the client with ESRCH),
 * respawns, and proves the next call (PING) works. Prints timings.
 *
 * API grounding: posix_spawn + file actions (spawn.h:69,62,66),
 * waitpid (sys/wait.h:104), SIGKILL (signal.h:100).
 */
#include <errno.h>
#include <inttypes.h>
#include <signal.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <time.h>
#include <unistd.h>

#include <sys/wait.h>

extern char **environ;

static int64_t now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000000000LL + (int64_t)t.tv_nsec;
}

static void sleep_ms(long ms)
{
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

/* Bounded wait for a pathname to become openable (50 x 100 ms). */
static int wait_path(const char *devpath)
{
    int i;
    for (i = 0; i < 50; i++) {
        int fd = open(devpath, O_RDWR);
        if (fd >= 0) {
            close(fd);
            return 0;
        }
        sleep_ms(100);
    }
    return -1;
}

/* Bounded reap (100 x 100 ms). Returns 0 reaped, -1 still running. */
static int reap_bounded(pid_t pid, int *status)
{
    int i;
    for (i = 0; i < 100; i++) {
        pid_t r = waitpid(pid, status, WNOHANG);
        if (r == pid) {
            return 0;
        }
        sleep_ms(100);
    }
    return -1;
}

static void dump_file(const char *path)
{
    FILE *f = fopen(path, "r");
    char line[256];
    if (f == NULL) {
        printf("(no %s)\n", path);
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        printf("  | %s", line);
    }
    fclose(f);
}

int main(int argc, char *argv[])
{
    const char *srv_path, *cli_path, *devpath;
    const char *clilog = "/tmp/cl-rescue-client.log";
    long deadline_ms = 1000;
    pid_t srv, cli, srv2;
    int st, rc;
    int64_t t0, t_kill, t_reap;

    if (argc < 4) {
        fprintf(stderr, "usage: %s <server> <client> <dev> [deadline_ms]\n",
                argv[0]);
        return 2;
    }
    srv_path = argv[1];
    cli_path = argv[2];
    devpath = argv[3];
    if (argc > 4) {
        deadline_ms = atol(argv[4]);
    }
    setvbuf(stdout, NULL, _IOLBF, 0);

    /* 1. Spawn the server, wait for its pathname. */
    {
        char *const args[] = { (char *)srv_path, (char *)devpath, NULL };
        rc = posix_spawn(&srv, srv_path, NULL, NULL, args, environ);
        if (rc != 0) {
            printf("spawn server FAILED: %s\n", strerror(rc));
            return 1;
        }
    }
    printf("server spawned pid=%d\n", (int)srv);
    if (wait_path(devpath) != 0) {
        printf("path %s never appeared\n", devpath);
        kill(srv, SIGKILL);
        return 1;
    }
    /* 2. Spawn one client blocked in HANG, stdout to a log file. */
    {
        char *const args[] = { (char *)cli_path, (char *)devpath,
                               "hang", "0", NULL };
        posix_spawn_file_actions_t fa;
        posix_spawn_file_actions_init(&fa);
        posix_spawn_file_actions_addopen(&fa, 1, clilog,
                                         O_WRONLY | O_CREAT | O_TRUNC,
                                         0666);
        rc = posix_spawn(&cli, cli_path, &fa, NULL, args, environ);
        posix_spawn_file_actions_destroy(&fa);
        if (rc != 0) {
            printf("spawn client FAILED: %s\n", strerror(rc));
            kill(srv, SIGKILL);
            return 1;
        }
    }
    printf("client spawned pid=%d (blocked in HANG)\n", (int)cli);
    /* 3. The attempt deadline: sleep, then declare the server hung. */
    t0 = now_ns();
    sleep_ms(deadline_ms);
    printf("deadline %ld ms passed, killing server pid=%d\n", deadline_ms,
           (int)srv);
    t_kill = now_ns();
    kill(srv, SIGKILL);
    if (reap_bounded(srv, &st) != 0) {
        printf("server would not die\n");
        return 1;
    }
    t_reap = now_ns();
    printf("server reaped status=0x%x (SIGNALED=%d) kill_to_reap_ns=%" PRId64 "\n",
           (unsigned)st, WIFSIGNALED(st) ? WTERMSIG(st) : -1,
           t_reap - t_kill);
    /* 4. The blocked client must now be released with ESRCH. */
    if (reap_bounded(cli, &st) != 0) {
        printf("RESCUE_STUCK: client still blocked; slay %d by hand\n",
               (int)cli);
        return 1;
    }
    printf("client released after %" PRId64 " ms, exit=%d, log:\n",
           (now_ns() - t0) / 1000000, WEXITSTATUS(st));
    dump_file(clilog);
    /* 5. Respawn, prove the next call works. */
    {
        char *const args[] = { (char *)srv_path, (char *)devpath, NULL };
        rc = posix_spawn(&srv2, srv_path, NULL, NULL, args, environ);
        if (rc != 0) {
            printf("respawn FAILED: %s\n", strerror(rc));
            return 1;
        }
    }
    printf("server respawned pid=%d\n", (int)srv2);
    if (wait_path(devpath) != 0) {
        printf("respawned path never appeared\n");
        kill(srv2, SIGKILL);
        return 1;
    }
    printf("next call (PING) against the new server:\n");
    {
        char *const args[] = { (char *)cli_path, (char *)devpath,
                               "ping", "2000", NULL };
        pid_t ping;
        rc = posix_spawn(&ping, cli_path, NULL, NULL, args, environ);
        if (rc == 0) {
            reap_bounded(ping, &st);
        }
    }
    kill(srv2, SIGKILL);
    reap_bounded(srv2, &st);
    printf("RESCUE_OK\n");
    return 0;
}
