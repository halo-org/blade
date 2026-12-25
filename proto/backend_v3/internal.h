#ifndef BLADE_OPT_V3_INTERNAL_H
#define BLADE_OPT_V3_INTERNAL_H

#include "backend.h"
#include <assert.h>
#include <stdbool.h>
#include <string.h>

#define EACH_BLOCK(f,b) for (int b = 0; b < (f)->nb; ++b)
#define EACH_INS(f,blk,j) for (int j = 0; j < (f)->b[blk].n; ++j)
#define ID(f,blk,j) ((f)->b[blk].id[j])

typedef struct {
    int count[NB], pred[NB][2], home[NV];
    unsigned dom[NB];
    bool calls, fields;
} CFG;

static inline Ins term(const Fn *f, int b) {
    return f->ins[ID(f,b,f->b[b].n - 1)];
}
static inline int succ(Ins t, int i) { return (t.k >> (8*i)) & 255; }
static inline int edges(Ins t) { return t.op == RET ? 0 : t.op == JMP ? 1 : 2; }
static inline bool dominates(const CFG *g, int a, int b) {
    return (g->dom[b] >> a) & 1;
}
static inline bool commutes(Op op) {
    return op == ADD || op == ADD32 || op == MUL || op == XOR || op == OR;
}

bool inspect(const Fn *f, CFG *g, int nf);
bool optimize(const Module *m, Fn *f, CFG *g, Stats *s, Stage stage);

int vectorize(const Fn *f, Stage stage, uint8_t *dst, int capacity);
#endif
