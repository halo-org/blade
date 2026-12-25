#define _POSIX_C_SOURCE 200809L
#include "wal.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void show(const Schedule *s, const Trace *t) {
    static const char *const names[] = {
        "idle", "append", "drop_write", "oom", "append_error", "begin",
        "backoff", "sync_error", "drop_reply", "ack", "recover"
    };
    static const char *const actors[] = { "", "writer", "flusher", "reboot" };
    puts("step actor   dt faults    input outcome      time end durable ack cutoff retry_at");
    for (unsigned i = 0; i < t->count; i++) {
        const Choice *c = &s->steps[i];
        const Event *e = &t->events[i];
        printf("%4u %-7s %2u %6u %08x %-12s %4u %3u %7u %3u %6u %8u\n",
               i, actors[c->actor], c->ticks, c->faults, c->value, names[e->outcome],
               e->now, e->end, e->durable, e->acknowledged, e->cutoff, e->retry_at);
    }
}

static bool replay(const Model *model, uint64_t seed, const Schedule *s, const Trace *t,
                   unsigned finding) {
    Schedule again;
    Trace copy;
    generate(seed, &again);
    return run(model, &again, &copy) == finding &&
           s->count == again.count && t->count == copy.count &&
           !memcmp(s->steps, again.steps, s->count * sizeof(Choice)) &&
           !memcmp(t->events, copy.events, t->count * sizeof(Event));
}

static double now(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) exit(EXIT_FAILURE);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static int bench(const Model *fixed) {
    enum { ROUNDS = 5, SEEDS = 16384 };
    double rates[ROUNDS];
    uint64_t checksum = 0;
    for (int r = 0; r < ROUNDS; r++) {
        double start = now();
        for (unsigned i = 0; i < SEEDS; i++) {
            Schedule s;
            Trace t;
            generate(i, &s);
            if (run(fixed, &s, &t) != HOLDS || t.count != STEPS) return EXIT_FAILURE;
            checksum += t.events[t.count - 1].acknowledged;
        }
        double rate = (double)SEEDS * STEPS / (now() - start);
        int j = r;
        while (j && rate < rates[j - 1]) {
            rates[j] = rates[j - 1];
            j--;
        }
        rates[j] = rate;
    }
    printf("sim_steps_per_sec=%.0f\nsteps_per_round=%u rounds=%u checksum=%" PRIu64 "\n",
           rates[ROUNDS / 2], SEEDS * STEPS, ROUNDS, checksum);
    return EXIT_SUCCESS;
}

int main(int argc, char **argv) {
    Model buggy, fixed;
    if (init(&buggy, true) != OK || init(&fixed, false) != OK) return EXIT_FAILURE;
    uint64_t seed;
    Schedule s;
    bool benchmark = argc == 2 && !strcmp(argv[1], "bench");
    if (argc == 3 && !strcmp(argv[1], "replay")) {
        char *end;
        errno = 0;
        seed = strtoull(argv[2], &end, 0);
        if (errno || argv[2][0] < '0' || argv[2][0] > '9' || *end) goto usage;
        generate(seed, &s);
    } else if (benchmark || (argc == 2 && !strcmp(argv[1], "discover"))) {
        if (!discover(durability, &buggy, 100000, &seed, &s)) return EXIT_FAILURE;
        printf("bug_discovery_seeds=%" PRIu64 "\n", seed + 1);
    } else goto usage;

    Trace t;
    unsigned finding = run(&buggy, &s, &t);
    bool exact = replay(&buggy, seed, &s, &t, finding);
    printf("seed=%" PRIu64 " finding=%s trace_len=%u\nreplay_deterministic=%d\n",
           seed, finding ? "lost_prefix" : "pass", t.count, exact);
    if (!exact || durability(&s, &fixed)) return EXIT_FAILURE;
    if (!benchmark) show(&s, &t);
    if (finding) {
        shrink(durability, &buggy, &s);
        if (run(&buggy, &s, &t) != finding || durability(&s, &fixed)) return EXIT_FAILURE;
        printf("shrunk_trace_len=%u\n", t.count);
        if (!benchmark) show(&s, &t);
    }
    return benchmark ? bench(&fixed) : EXIT_SUCCESS;
usage:
    fprintf(stderr, "usage: %s discover | replay <u64-seed> | bench\n", argv[0]);
    return 2;
}
