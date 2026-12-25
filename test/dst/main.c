#define _POSIX_C_SOURCE 200809L
#include "dst.h"

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char *const name[] = {"wal", "cache"};

static double now(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) exit(1);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static void show(const Schedule *s, const Trace *t)
{
    static const char *const outcome[] = {
        "idle", "append", "start", "sync", "recover", "hit", "miss", "verify",
        "publish", "io-error", "backoff", "dropped", "oom"
    };
    puts("turn actor dt faults    input outcome   time state");
    for (unsigned j = 0; j < t->count; ++j) {
        Choice c = s->steps[j];
        Event e = t->events[j];
        printf("%4u %5u %2u %6u %08x %-9s %4u %u %u %u %u\n", j, c.actor, c.ticks,
               c.faults, c.value, outcome[e.outcome], e.now,
               e.state[0], e.state[1], e.state[2], e.state[3]);
    }
}

static bool witness(enum Workload w, bool replay, uint64_t seed, bool verbose)
{
    Schedule s;
    if (replay) generate(w, seed, &s);
    else if (!discover(w, 100000, &seed, &s)) return false;
    Trace t;
    if (run(w, false, &s, &t) != HOLDS) return false;
    enum Finding f = run(w, true, &s, &t);
    printf("workload=%s seed=%" PRIu64 " finding=%u turns=%u\n", name[w], seed, f, t.count);
    if (verbose) show(&s, &t);
    if (f == HOLDS) return replay;
    unsigned before = t.count;
    double start = now();
    shrink(w, &s);
    double elapsed = now() - start;
    if (!minimal(w, &s) || run(w, true, &s, &t) != f || (!replay && t.count >= before)) return false;
    printf("shrunk_turns=%u deletion_minimal=1", t.count);
    if (!verbose) printf(" shrink_us=%.3f", elapsed * 1e6);
    putchar('\n');
    if (verbose) show(&s, &t);
    return true;
}

static void bench(void)
{
    enum { ROUNDS = 7, SEEDS = 16384 };
    double times[ROUNDS];
    uint64_t checksum = 0;
    for (unsigned r = 0; r < ROUNDS; ++r) {
        double start = now();
        for (unsigned i = 0; i < SEEDS; ++i) {
            for (enum Workload w = WAL; w <= CACHE; ++w) {
                Schedule s;
                Trace t;
                generate(w, i, &s);
                if (run(w, false, &s, &t) != HOLDS || t.count != STEPS) exit(1);
                checksum += t.events[STEPS - 1].state[0];
            }
        }
        double elapsed = now() - start;
        unsigned j = r;
        while (j && times[j - 1] > elapsed) {
            times[j] = times[j - 1];
            --j;
        }
        times[j] = elapsed;
    }
    printf("sim_steps_per_sec=%.0f steps_per_round=%u rounds=%u checksum=%" PRIu64 "\n",
           2.0 * SEEDS * STEPS / times[ROUNDS / 2], 2 * SEEDS * STEPS, ROUNDS, checksum);
}

int main(int argc, char **argv)
{
    if (!check_dag() || !check_trust()) return 1;
    bool benchmark = argc == 2 && !strcmp(argv[1], "bench");
    if (benchmark || (argc == 2 && !strcmp(argv[1], "discover"))) {
        unsigned found = 0;
        for (enum Workload w = WAL; w <= CACHE; ++w)
            if (witness(w, false, 0, !benchmark)) ++found;
        printf("bugs_found_and_shrunk=%u\n", found);
        if (found != 2) return 1;
        if (benchmark) bench();
        return 0;
    }
    if (argc == 4 && !strcmp(argv[1], "replay")) {
        char *end;
        errno = 0;
        uint64_t seed = strtoull(argv[3], &end, 0);
        if (!errno && *argv[3] >= '0' && *argv[3] <= '9' && !*end)
            for (enum Workload w = WAL; w <= CACHE; ++w)
                if (!strcmp(argv[2], name[w])) return !witness(w, true, seed, true);
    }
    fprintf(stderr, "usage: %s bench | discover | replay wal|cache SEED\n", argv[0]);
    return 2;
}
