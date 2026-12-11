/* Codelab step 1 client: open(path) + MINI_DCMD_IDENT, print the
 * serving server's pid + label. */
#include <devctl.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "mini_proto.h"

int main(int argc, char *argv[])
{
    const char *path = (argc > 1) ? argv[1] : "/dev/codelab/mini";
    mini_ident_t ident;
    int fd, rc;

    fd = open(path, O_RDWR);
    if (fd < 0) {
        printf("CLIENT path=%s open FAILED: %s\n", path, strerror(errno));
        return 1;
    }
    memset(&ident, 0, sizeof(ident));
    rc = devctl(fd, MINI_DCMD_IDENT, &ident, sizeof(ident), NULL);
    if (rc != 0) {
        printf("CLIENT path=%s devctl FAILED: %s\n", path, strerror(rc));
        close(fd);
        return 1;
    }
    printf("CLIENT path=%s served-by pid=%d label=%s\n", path,
           (int)ident.pid, ident.label);
    close(fd);
    return 0;
}
