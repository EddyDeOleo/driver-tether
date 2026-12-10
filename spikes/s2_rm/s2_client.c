/* S2 client: open(path) + S2_DCMD_IDENT, print serving pid + label. */
#include <devctl.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "s2_proto.h"

int main(int argc, char *argv[])
{
    const char *path = (argc > 1) ? argv[1] : "/dev/spike/test";
    s2_ident_t ident;
    int fd, rc;

    fd = open(path, O_RDWR);
    if (fd < 0) {
        printf("CLIENT pid=%d path=%s open FAILED: %s\n", (int)getpid(),
               path, strerror(errno));
        return 1;
    }
    memset(&ident, 0, sizeof(ident));
    rc = devctl(fd, S2_DCMD_IDENT, &ident, sizeof(ident), NULL);
    if (rc != 0) {
        printf("CLIENT pid=%d path=%s devctl FAILED: %s\n", (int)getpid(),
               path, strerror(errno));
        close(fd);
        return 1;
    }
    printf("CLIENT pid=%d path=%s served-by pid=%d label=%s\n", (int)getpid(),
           path, (int)ident.pid, ident.label);
    close(fd);
    return 0;
}
