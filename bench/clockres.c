/* clockres: characterize guest clock resolution for B1.
 *
 * Prints clock_getres(CLOCK_MONOTONIC), the distribution of consecutive
 * clock_gettime deltas, SYSPAGE_ENTRY(qtime)->cycles_per_sec and flags,
 * and consecutive ClockCycles deltas. Method notes in bench/B1.md.
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#include <sys/neutrino.h>
#include <sys/syspage.h>

static uint64_t now_ns(void)
{
    struct timespec t;

    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ULL + (uint64_t)t.tv_nsec;
}

int main(void)
{
    struct timespec res;
    uint64_t prev, dmin = ~0ULL, z = 0, eq1ms = 0, other = 0;
    uint64_t c0, cmin = ~0ULL, cz = 0;
    uint64_t cps, flags;
    unsigned long i, n = 200000;

    prev = now_ns();
    for (i = 0; i < n; i++) {
        uint64_t t = now_ns(), d = t - prev;

        prev = t;
        if (d == 0) {
            z++;
        } else {
            if (d < dmin) {
                dmin = d;
            }
            if (d == 1000000ULL) {
                eq1ms++;
            } else {
                other++;
            }
        }
    }
    printf("gettime: n=%lu zero=%" PRIu64 " min_nonzero_ns=%" PRIu64
           " eq1ms=%" PRIu64 " other=%" PRIu64 "\n",
           n, z, dmin, eq1ms, other);
    if (clock_getres(CLOCK_MONOTONIC, &res) == 0) {
        printf("clock_getres=%ldns\n",
               res.tv_sec * 1000000000L + res.tv_nsec);
    }
    cps = SYSPAGE_ENTRY(qtime)->cycles_per_sec;
    flags = SYSPAGE_ENTRY(qtime)->flags;
    printf("cycles_per_sec=%" PRIu64 " qtime_flags=0x%" PRIx64
           " global_cycles=%d\n",
           cps, flags,
           (flags & QTIME_FLAG_GLOBAL_CLOCKCYCLES) != 0);
    c0 = ClockCycles();
    for (i = 0; i < n; i++) {
        uint64_t c = ClockCycles(), d = c - c0;

        c0 = c;
        if (d == 0) {
            cz++;
        } else if (d < cmin) {
            cmin = d;
        }
    }
    printf("cycles: n=%lu zero=%" PRIu64 " min_nonzero=%" PRIu64
           " min_nonzero_ns=%" PRIu64 "\n",
           n, cz, cmin,
           (uint64_t)(cps != 0 ? cmin * 1000000000ULL / cps : 0));
    return 0;
}
