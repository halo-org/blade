#define _POSIX_C_SOURCE 200809L
#include "mir.h"
#include <stdio.h>
#include <time.h>

static const struct { const char *name; void (*run)(void); } alg[] = {
    {"linear", linear}, {"color", color}, {"tree", tree}
};
static uint64_t now(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) abort();
    return t.tv_sec*UINT64_C(1000000000) + t.tv_nsec;
}
static int compare(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

int main(int argc, char **argv) {
    bool check = argc == 2 && !strcmp(argv[1],"check");
    if (!check && argc != 1) return 2;
    if (!check) puts("allocator,kernel,ops,alloc_time_us,total_spills,reloads,total_reg_moves,callee_saves,verifier_pass");
    for (int k = 0; names[k]; ++k) {
        build(k);
        prepare();
        for (int i = 0; i < 3; ++i) {
            Stats expected;
            alg[i].run();
            if (!lower(&expected,true)) {
                fprintf(stderr,"allocation verification failed: %s/%s\n", alg[i].name,names[k]);
                return 1;
            }
            if (!names[k+1]) negative_tests();
            if (check) continue;
            // Median of 11 batches. Charge graph construction, allocation
            // and all copy lowering; exclude common MIR liveness and checks.
            uint64_t times[11];
            int reps = 1;
            for (int sample = 0; sample < 11; ++sample) {
                uint64_t start = now();
                for (int rep = 0; rep < reps; ++rep) {
                    Stats s;
                    alg[i].run();
                    if (!lower(&s,false) || s.stores != expected.stores || s.loads != expected.loads ||
                        s.moves != expected.moves || s.saves != expected.saves) abort();
                }
                uint64_t elapsed = now()-start;
                if (!sample && elapsed < 1000000 && reps < 4096) {
                    reps *= 2;
                    --sample;
                    continue;
                }
                times[sample] = elapsed / reps;
            }
            qsort(times,11,sizeof *times,compare);
            printf("%s,%s,%d,%.3f,%d,%d,%d,%d,1\n",alg[i].name,names[k],n,
                   times[5]/1000.0,expected.stores,expected.loads,expected.moves,expected.saves);
        }
    }
    if (check) {
        for (unsigned seed = 0; seed < 256; ++seed) {
            stress(seed);
            prepare();
            for (int i = 0; i < 3; ++i) {
                Stats stats;
                alg[i].run();
                if (!lower(&stats,true)) {
                    fprintf(stderr,"verification failed: %s/seed %u\n",alg[i].name,seed);
                    return 1;
                }
            }
        }
        puts("30 kernel and 768 stress allocations verified; negative controls rejected");
    }
    return 0;
}
