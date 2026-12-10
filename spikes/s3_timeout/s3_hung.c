/* S3 hung server: receives messages and NEVER replies.
 *
 * Usage: s3_hung [info_path=/tmp/s3hung.info] [log_path=/tmp/s3hung.log]
 * Writes "pid chid" to info_path for the client, then loops MsgReceive,
 * appending one line per received message to log_path. Runs until slain.
 *
 * API grounding: ChannelCreate / MsgReceive / MsgInfo: sys/neutrino.h.
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <sys/neutrino.h>

int main(int argc, char *argv[])
{
    const char *info_path = "/tmp/s3hung.info";
    const char *log_path = "/tmp/s3hung.log";
    FILE *info, *log;
    int chid;
    unsigned long count = 0;
    char msgbuf[64];

    if (argc > 1) {
        info_path = argv[1];
    }
    if (argc > 2) {
        log_path = argv[2];
    }
    chid = ChannelCreate(0);
    if (chid < 0) {
        fprintf(stderr, "s3_hung: ChannelCreate failed: %s\n",
                strerror(errno));
        return 1;
    }
    info = fopen(info_path, "w");
    if (info == NULL) {
        fprintf(stderr, "s3_hung: fopen(%s) failed: %s\n", info_path,
                strerror(errno));
        return 1;
    }
    fprintf(info, "%d %d\n", (int)getpid(), chid);
    fclose(info);
    log = fopen(log_path, "w");
    if (log == NULL) {
        fprintf(stderr, "s3_hung: fopen(%s) failed: %s\n", log_path,
                strerror(errno));
        return 1;
    }
    setvbuf(log, NULL, _IONBF, 0);
    printf("READY pid=%d chid=%d info=%s\n", (int)getpid(), chid, info_path);
    fflush(stdout);
    for (;;) {
        int rcvid = MsgReceive(chid, msgbuf, sizeof(msgbuf), NULL);
        if (rcvid < 0) {
            fprintf(log, "MsgReceive failed: %s\n", strerror(errno));
            continue;
        }
        if (rcvid == 0) {
            fprintf(log, "got pulse\n");
            continue;
        }
        count++;
        fprintf(log, "got #%lu rcvid=%d byte0=0x%02x (NOT replying)\n", count,
                rcvid, (unsigned char)msgbuf[0]);
        /* Deliberately never reply. */
    }
    return 0;
}
