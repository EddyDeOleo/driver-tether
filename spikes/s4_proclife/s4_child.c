/* S4 child: long-running process for spawn/kill/stop experiments. */
#include <stdio.h>
#include <unistd.h>

int main(void)
{
    printf("CHILD ready pid=%d\n", (int)getpid());
    fflush(stdout);
    for (;;) {
        sleep(60);
    }
    return 0;
}
