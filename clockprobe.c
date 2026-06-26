/*
 * clockprobe — a dependency-free probe for a coarse / cached CLOCK_REALTIME.
 *
 * Reads CLOCK_REALTIME directly via clock_gettime(2) — no `date`, no coreutils,
 * no BusyBox %N quirks. On a healthy host the wall clock advances continuously
 * (nanosecond granularity). On a host whose runtime virtualizes/caches the clock
 * (the failure we hit on some Bunny Magic Containers hosts) it only advances in
 * ~1-second steps, which this prints plainly and flags as BAD.
 *
 * Output per cycle:
 *   1. Six raw CLOCK_REALTIME reads ~100 ms apart. A healthy clock shows the
 *      fractional seconds advancing each line; a 1 Hz clock repeats the same
 *      value and then jumps by a whole second.
 *   2. A VERDICT: the smallest positive increment observed during a 2 s probe
 *      (bounded by CLOCK_MONOTONIC so a frozen wall clock can't hang it), plus
 *      the implied update rate. >1 ms granularity = BAD.
 *
 * Set PROBE_ONCE=1 to run a single cycle and exit (otherwise it loops, so you
 * can leave it running and watch which hosts report BAD).
 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

static int64_t read_ns(clockid_t clk) {
    struct timespec t;
    clock_gettime(clk, &t);
    return (int64_t)t.tv_sec * 1000000000LL + t.tv_nsec;
}

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0); /* line-buffered for container logs */

    const char *region = getenv("BUNNYNET_MC_REGION");
    if (!region) region = getenv("PMTIME_REGION");
    if (!region) region = "?";
    char host[256] = "?";
    gethostname(host, sizeof(host));

    const int64_t GATE_NS   = 1000000LL;      /* 1 ms — coarser than this is unfit */
    const int64_t BUDGET_NS = 2000000000LL;   /* 2 s monotonic probe budget         */
    const int once = getenv("PROBE_ONCE") != NULL;

    for (;;) {
        printf("[%s/%s] six raw CLOCK_REALTIME reads, ~100ms apart:\n", region, host);
        for (int i = 0; i < 6; i++) {
            struct timespec t;
            clock_gettime(CLOCK_REALTIME, &t);
            printf("    %lld.%09ld\n", (long long)t.tv_sec, t.tv_nsec);
            struct timespec nap = {0, 100000000L}; /* 100 ms */
            nanosleep(&nap, NULL);
        }

        int64_t start = read_ns(CLOCK_MONOTONIC);
        int64_t prev  = read_ns(CLOCK_REALTIME);
        int64_t min_delta = -1;
        long reads = 0;
        while (read_ns(CLOCK_MONOTONIC) - start < BUDGET_NS) {
            int64_t v = read_ns(CLOCK_REALTIME);
            int64_t d = v - prev;
            reads++;
            if (d > 0 && (min_delta < 0 || d < min_delta)) min_delta = d;
            prev = v;
        }

        if (min_delta < 0) {
            printf("[%s/%s] VERDICT: FROZEN — CLOCK_REALTIME did not advance in 2s "
                   "over %ld reads (update rate < 0.5 Hz)\n\n", region, host, reads);
        } else {
            double step_ms = (double)min_delta / 1e6;
            double rate_hz = 1e9 / (double)min_delta;
            const char *verdict = (min_delta > GATE_NS)
                ? "BAD — quantized/cached clock"
                : "OK — fine-grained";
            printf("[%s/%s] VERDICT: %s; smallest step %.6f ms (~%.2f Hz updates), "
                   "%ld reads in 2s\n\n", region, host, verdict, step_ms, rate_hz, reads);
        }

        if (once) break;
        sleep(3);
    }
    return 0;
}
