#ifndef QUANT_H
#define QUANT_H

#include "blade.h"

enum { ARRAYS = 5, WIDTH = 20, RULES = 12 };
_Static_assert(ARRAYS * WIDTH < Z && WIDTH < 32, "ground VC limits");

/* Half-open bounded quantifier over integer arrays. Body: left(i) equals
   right(i), or left(i) - right(i) <= delta. Trigger: left(i). */
typedef struct { int array, offset; } Read;
typedef struct {
    int lo, hi;
    Read left, right;
    int delta;
    bool eq;
} Forall;

/* Trusted input: read-over-store normalized to the original integer cells.
   Each version is a snapshot of cell IDs. A bag goal instead compares the
   two multisets of reads over the indicated interval. */
typedef struct {
    int width, arrays, nr;
    int cell[ARRAYS][WIDTH];
    Forall rule[RULES], goal;
    bool bag;
} Problem;

typedef struct {
    uint32_t instances[RULES];
    int induction;              /* 1-based premise, zero disables induction */
    int image[WIDTH];           /* bag witness: left position -> right position */
} Plan;
typedef struct { Plan plan; Result step, conclusion; } Certificate;

static inline int read_id(const Problem *p, Read r, int i) {
    return p->cell[r.array][i + r.offset];
}
static inline uint32_t domain(Forall q) {
    return (1u << q.hi) - (1u << q.lo);
}

/* Only constructor semantics and replay are shared. The replay executable
   links neither proof search nor matching. */
bool ground(const Problem *p, const Plan *plan, VC *v);
bool induction_vc(const Problem *p, int id, VC *v);
bool replay(const Problem *p, const Certificate *c);
int discharge(const Problem *p, Certificate *c);
void example(Problem *p, int id);

#endif
