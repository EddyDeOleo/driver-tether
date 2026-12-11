/* Codelab step 4: raw-channel hung server (never replies).
 *
 * Usage: hung_srv [info_path=/tmp/cl-hung.info]
 * Writes "pid chid" to info_path, then loops MsgReceive without ever
 * replying. Runs until slain.
 *
 * API grounding: ChannelCreate / MsgReceive (sys/neutrino.h:732,775).
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <sys/neutrino.h>

int main(int argc, char *argv[])
{
    const char *info_path = "/tmp/cl-hung.info";
    FILE *info;
    int chid;
    unsigned long count = 0;
    char msgbuf[64];

    if (argc > 1) {
        info_path = argv[1];
    }
    chid = ChannelCreate(0);
    if (chid < 0) {
        fprintf(stderr, "hung_srv: ChannelCreate failed: %s\n",
                strerror(errno));
        return 1;
    }
    info = fopen(info_path, "w");
    if (info == NULL) {
        fprintf(stderr, "hung_srv: fopen(%s) failed: %s\n", info_path,
                strerror(errno));
        return 1;
    }
    fprintf(info, "%d %d\n", (int)getpid(), chid);
    fclose(info);
    printf("READY pid=%d chid=%d info=%s\n", (int)getpid(), chid,
           info_path);
    fflush(stdout);
    for (;;) {
        int rcvid = MsgReceive(chid, msgbuf, sizeof(msgbuf), NULL);
        if (rcvid <= 0) {
            continue; /* error or pulse: ignore */
        }
        count++;
        /* Deliberately never reply. */
        (void)count;
    }
    return 0;
}
