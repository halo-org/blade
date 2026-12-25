#define _POSIX_C_SOURCE 200809L
#include "blade.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

void build(VC *, int id, bool bug);
static VC v;
static Result r;

enum { RUNS = 11 };
static int64_t ns(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) abort();
    return ts.tv_sec * INT64_C(1000000000) + ts.tv_nsec;
}
static int cmp(const void *a, const void *b) {
    int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
    return (x > y) - (x < y);
}

int main(int argc, char **argv) {
    FILE *file = argc == 2 ? fopen(argv[1], "wb") : NULL;
    if (!file) return 1;
    int64_t times[100];
    int restarts = 0, cycles = 0, explanations = 0;
    for (int id = 0; id < 100; ++id) {
        int64_t samples[RUNS];
        for (int k = 0; k < RUNS; ++k) {
            int64_t start = ns();
            build(&v,id,false);
            Stats stats = solve(&v,&r);
            samples[k] = ns() - start;
            if (r.verdict != UNSAT) {
                fprintf(stderr,"VC %d: invalid refutation\n",id);
                return 1;
            }
            if (!k) {
                restarts += stats.restarts;
                cycles += stats.cycles;
                explanations += stats.explanations;
            }
        }
        qsort(samples, RUNS, sizeof(*samples), cmp);
        times[id] = samples[RUNS/2];
        /* Native int stream: proof length, proof, mutant model. No padding
           from unwritten trace space or unchecked length fields. */
        if (fwrite(&r.len,sizeof(int),1,file) != 1 ||
            fwrite(r.trace,sizeof(int),r.len,file) != (size_t)r.len) return 1;
        build(&v,id,true);
        solve(&v,&r);
        if (r.verdict != SAT || !check(&v,&r)) {
            fprintf(stderr,"VC %d: invalid counterexample\n",id);
            return 1;
        }
        if (fwrite(&r.model,sizeof(Model),1,file) != 1) return 1;
    }
    if (fclose(file) || !restarts || !cycles || !explanations) return 1;
    qsort(times,100,sizeof(*times),cmp);
    puts("100/100 discharged; 100/100 proof traces and 100/100 mutant models verified");
    printf("restarts=%d cycles=%d explanations=%d\n",restarts,cycles,explanations);
    printf("build+solve+check, per-VC median of %d: median_vc_ms=%.6f p99_vc_ms=%.6f\n",
           RUNS, (times[49]+times[50])/2e6, times[98]/1e6);
    return 0;
}
