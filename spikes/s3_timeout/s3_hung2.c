/* S3 UNBLOCK-flag test server: ChannelCreate(flags), receives ONE message,
 * then sleeps WITHOUT receiving again (simulates a wedged server that can
 * never ack an unblock). If the channel has _NTO_CHF_UNBLOCK and the client
 * arms TimerTimeout, the client's unblock pends on server ack -> HANG.
 * With flags=0 the same client must time out cleanly.
 * Usage: s3_hung2 [info_path] [0|unblock]
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <sys/neutrino.h>

int main(int argc, char *argv[])
{
    const char *info_path = "/tmp/s3hung2.info";
    unsigned flags = 0;
    FILE *info;
    int chid;
    char msgbuf[64];

    if (argc > 1) {
        info_path = argv[1];
    }
    if (argc > 2 && strcmp(argv[2], "unblock") == 0) {
        flags = _NTO_CHF_UNBLOCK;
    }
    chid = ChannelCreate(flags);
    if (chid < 0) {
        fprintf(stderr, "hung2: ChannelCreate failed: %s\n",
                strerror(errno));
        return 1;
    }
    info = fopen(info_path, "w");
    if (info == NULL) {
        fprintf(stderr, "hung2: fopen(%s) failed: %s\n", info_path,
                strerror(errno));
        return 1;
    }
    fprintf(info, "%d %d\n", (int)getpid(), chid);
    fclose(info);
    printf("READY pid=%d chid=%d flags=0x%x\n", (int)getpid(), chid, flags);
    fflush(stdout);
    for (;;) {
        int rcvid = MsgReceive(chid, msgbuf, sizeof(msgbuf), NULL);
        printf("hung2: received rcvid=%d byte0=0x%02x, now wedging\n",
               rcvid, (unsigned char)msgbuf[0]);
        fflush(stdout);
        for (;;) {
            sleep(3600); /* wedged: never receives again, never replies */
        }
    }
    return 0;
}
