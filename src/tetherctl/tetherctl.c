/* tetherctl: minimal incident-log reporter (Day 3, T8).
 *
 * usage: tetherctl report <logfile>
 *        tetherctl --help
 * Pretty-prints the incident log written by tether-i2c --log. One table
 * row per incident; comment/blank lines skipped; unparsable lines go to
 * stderr verbatim with a marker. Exit 0 unless the log cannot be read.
 */
#include <stdio.h>
#include <string.h>

static void usage(const char *prog)
{
    fprintf(stderr, "usage: %s report <logfile>\n", prog);
    fprintf(stderr, "       %s --help\n", prog);
}

int main(int argc, char *argv[])
{
    const char *path;
    FILE *f;
    char line[512];
    unsigned long count = 0;

    if (argc == 2 && strcmp(argv[1], "--help") == 0) {
        usage(argv[0]);
        return 0;
    }
    if (argc != 3 || strcmp(argv[1], "report") != 0) {
        usage(argv[0]);
        return 2;
    }
    path = argv[2];
    f = fopen(path, "r");
    if (f == NULL) {
        fprintf(stderr, "tetherctl: cannot open %s\n", path);
        return 1;
    }
    printf("%-5s %-15s %-10s %-6s %-6s %-9s %-7s %s\n", "SEQ",
           "TYPE", "OP", "A", "D", "RECOVERY", "OUTCOME", "T(ms)");
    while (fgets(line, sizeof(line), f) != NULL) {
        unsigned long seq;
        long long t;
        char type[32];
        unsigned int op;
        long a, d, rec;
        int outcome;

        if (line[0] == '#' || line[0] == '\n') {
            continue;
        }
        if (sscanf(line, "seq=%lu t=%lldms type=%31s op=%x A=%ldms "
                   "D=%ldms recovery=%ldms outcome=%d",
                   &seq, &t, type, &op, &a, &d, &rec, &outcome) != 8) {
            fprintf(stderr, "tetherctl: bad line: %s", line);
            continue;
        }
        printf("%-5lu %-15s %#-10x %-6ld %-6ld %-9ld %-7d %lld\n", seq,
               type, op, a, d, rec, outcome, t);
        count++;
    }
    fclose(f);
    printf("%lu incident(s) from %s\n", count, path);
    return 0;
}
