#define _POSIX_C_SOURCE 200809L
#include "corpus.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>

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

/* Native x86-64 stream. No goal or hypothesis comes from the solver.
   Write only initialized model components and the active lemma fields. */
#define WRITE(p,n) if (fwrite((p),sizeof(*(p)),(n),stdout)!=(size_t)(n)) return 1
static int output(bool sat) {
    if (sat) {
        WRITE(r.model.bit+1,v.n);
        WRITE(r.model.value+1,v.nt);
        WRITE(r.model.z,v.nz);
    } else {
        for (int j=0; j<v.nb; ++j) {
            Cert *c = &r.lemmas[j];
            WRITE(&c->kind,1);
            if (c->kind==BOUNDS) { WRITE(c->facts,v.bv[j].formula.n); }
            if (c->kind==REWRITE) { WRITE(&c->rule,1); }
        }
        WRITE(&r.len,1);
        WRITE(r.trace,r.len);
    }
    return 0;
}

int main(int argc, char **argv) {
    /* --proofs emits only the 165 refutations, without timing or models. */
    bool proofs_only = argc == 2 && !strcmp(argv[1], "--proofs");
    if (argc != 1 && !proofs_only) return 2;
    int runs = proofs_only ? 1 : RUNS;
    int64_t times[VALID];
    int cycles=0, explanations=0, kinds[BLAST+1]={0};
    for (int id=0; id<VALID; ++id) {
        build(&v,id,false);
        int64_t samples[RUNS];
        for (int k=0; k<runs; ++k) {
            int64_t start = ns();
            Stats stats = solve(&v,&r); /* includes check on the immutable VC */
            samples[k] = ns() - start;
            if (r.verdict != UNSAT) {
                fprintf(stderr,"VC %d: missing proof\n",id);
                return 1;
            }
            if (!k) {
                cycles += stats.cycles;
                explanations += stats.explanations;
            }
        }
        qsort(samples,runs,sizeof(*samples),cmp);
        times[id] = samples[runs/2];
        for (int j=0; j<v.nb; ++j) {
            unsigned kind=r.lemmas[j].kind;
            if (!kind || kind>BLAST) return 1;
            ++kinds[kind];
        }
        if (output(false)) return 1;
    }
    if (proofs_only) return fflush(stdout) != 0;
    for (int id=0; id<INVALID; ++id) {
        build(&v,id,true);
        solve(&v,&r);
        if (r.verdict != SAT || output(true)) {
            fprintf(stderr,"VC %d: missing counterexample\n",id);
            return 1;
        }
    }
    if (fflush(stdout) || !cycles || !explanations || !kinds[BOUNDS] ||
        !kinds[REWRITE] || !kinds[BLAST]) return 1;
    qsort(times,VALID,sizeof(*times),cmp);
    fprintf(stderr,"valid=%d invalid=%d cycles=%d euf=%d bounds=%d rewrite=%d blast=%d\n",
            VALID,INVALID,cycles,explanations,kinds[BOUNDS],kinds[REWRITE],kinds[BLAST]);
    fprintf(stderr,"median_solve_check_us=%.3f (median of %d runs per valid VC)\n",
            times[VALID/2]/1000.0,RUNS);
    return 0;
}
