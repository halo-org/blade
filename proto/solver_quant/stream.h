#ifndef STREAM_H
#define STREAM_H
#include "quant.h"
#include <stdio.h>

/* Native stream for separate-process replay against the fixed VC suite. */
static inline bool transfer(FILE *file, void *data, size_t n, bool write) {
    return write ? fwrite(data,1,n,file) == n : fread(data,1,n,file) == n;
}

static inline bool trace(FILE *f, Result *r, bool write) {
    if (!transfer(f,&r->verdict,sizeof(int),write)) return false;
    if (r->verdict == SAT) return transfer(f,&r->model,sizeof r->model,write);
    return r->verdict == UNSAT && transfer(f,&r->len,sizeof(int),write) &&
           r->len > 0 && r->len <= P && transfer(f,r->trace,r->len*sizeof(int),write);
}

static inline bool certificate(FILE *f, Certificate *c, bool write) {
    return transfer(f,&c->plan,sizeof c->plan,write) &&
           (!c->plan.induction || trace(f,&c->step,write)) &&
           trace(f,&c->conclusion,write);
}
#endif
