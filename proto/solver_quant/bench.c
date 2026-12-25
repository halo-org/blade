#define _POSIX_C_SOURCE 200809L
#include "stream.h"
#include <inttypes.h>
#include <stdlib.h>
#include <time.h>

static double now(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC,&ts)) abort();
    return ts.tv_sec*1000.0 + ts.tv_nsec/1e6;
}

static int order(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static void witness(const Problem *p, const Model *m, int id) {
    Forall g = p->goal;
    printf("counterexample %d:",id);
    for (int i = g.lo; i < g.hi; ++i)
        printf(" %" PRId64, m->z[read_id(p,g.left,i)]);
    printf(" %s", p->bag ? "not-permutation" : g.eq ? "!=" : "not-<=");
    for (int i = g.lo; i < g.hi; ++i)
        printf(" %" PRId64, m->z[read_id(p,g.right,i)]);
    if (!p->bag && !g.eq) printf(" (delta %d)",g.delta);
    puts("");
}

int main(int argc, char **argv) {
    static Certificate c;
    enum { REP = 101, BATCH = 4 };
    FILE *out = argc == 2 ? fopen(argv[1],"wb") : NULL;
    if (!out) return 1;
    int valid = 0, mutants = 0, checked = 0, used = 0, total = 0, induction = 0;
    double medians[40];
    for (int id = 0; id < 40; ++id) {
        Problem p;
        example(&p,id);
        double samples[REP];
        int expected = id < 30 ? UNSAT : SAT;
        if (discharge(&p,&c) != expected) return 1;
        for (int i = 0; i < REP; ++i) {
            double start = now();
            for (int j = 0; j < BATCH; ++j)
                if (discharge(&p,&c) != expected) return 1;
            samples[i] = (now() - start)/BATCH;
        }
        qsort(samples,REP,sizeof(double),order);
        medians[id] = samples[REP/2];
        if (!certificate(out, &c, true)) return 1;
        checked += replay(&p,&c);
        if (id < 30) {
            valid += c.conclusion.verdict == UNSAT;
            induction += c.plan.induction != 0;
            for (int j = 0; j < p.nr; ++j) {
                total += p.rule[j].hi - p.rule[j].lo;
                for (uint32_t mask = c.plan.instances[j]; mask; mask &= mask-1) ++used;
            }
        } else {
            mutants += c.conclusion.verdict == SAT;
            witness(&p,&c.conclusion.model,id);
        }
    }
    if (fclose(out)) return 1;
    qsort(medians,40,sizeof(double),order);
    printf("valid_discharged_pct=%.2f mutants_caught_pct=%.2f cert_verified_pct=%.2f\n",
           100.*valid/30,100.*mutants/10,100.*checked/40);
    printf("median_vc_ms=%.7f instances=%d/%d inductions=%d\n",
           (medians[19]+medians[20])/2,used,total,induction);
    return checked != 40 || valid != 30 || mutants != 10 || induction != 6 || used >= total;
}
