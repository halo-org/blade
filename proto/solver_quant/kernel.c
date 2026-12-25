#include "quant.h"
#include <limits.h>

static int predicate(VC *v, const Problem *p, Forall f, int i, int j) {
    int x = read_id(p, f.left, i), y = read_id(p, f.right, j);
    int a = le(v, x, y, f.eq ? 0 : f.delta);
    return f.eq ? both(v, a, le(v, y, x, 0)) : a;
}

/* For integer induction along an adjacent-edge quantifier, prove the
   base and preservation with NO premises about the concrete arrays.
   cap represents start + k*delta for arbitrary k. The reversed orientation
   traverses the same interval from hi down to lo. */
bool induction_vc(const Problem *p, int id, VC *v) {
    if (id <= 0 || id > p->nr) return false;
    Forall f = p->rule[id-1];
    if (f.eq || f.left.array != f.right.array || f.hi >= p->width ||
        !((f.left.offset == 1 && f.right.offset == 0) ||
          (f.left.offset == 0 && f.right.offset == 1))) return false;
    init(v);
    int x = integer(v), y = integer(v), cap = integer(v);
    int base = le(v, x, x, 0);
    int ih = le(v, x, cap, 0), edge = le(v, y, x, f.delta);
    int guard = both(v, ih, edge);
    int step = either(v, -guard, le(v, y, cap, f.delta));
    assume(v, -both(v, base, step));
    return true;
}

bool ground(const Problem *p, const Plan *plan, VC *v) {
    init(v);
    for (int i = 0; i < p->arrays * p->width; ++i) integer(v);
    for (int j = 0; j < RULES; ++j) {
        uint32_t mask = plan->instances[j];
        if (!mask) continue;
        if (j >= p->nr || (mask & ~domain(p->rule[j]))) return false;
        for (int i = 0; mask; ++i, mask >>= 1)
            if (mask & 1) assume(v, predicate(v, p, p->rule[j], i, i));
    }
    if (plan->induction) {
        if (plan->induction < 1 || plan->induction > p->nr) return false;
        Forall f = p->rule[plan->induction-1];
        int64_t d = (int64_t)(f.hi - f.lo) * f.delta;
        if (d < INT_MIN || d > INT_MAX || f.hi >= p->width) return false;
        int a = f.left.offset ? f.hi : f.lo, b = f.left.offset ? f.lo : f.hi;
        const int *cell = p->cell[f.left.array];
        assume(v, le(v, cell[a], cell[b], (int)d));
    }
    Forall g = p->goal;
    uint32_t seen = 0;
    int goal = 1;
    for (int i = g.lo; i < g.hi; ++i) {
        int j = p->bag ? plan->image[i] : i;
        if (j < g.lo || j >= g.hi || (seen & (1u << j))) return false;
        seen |= 1u << j;
        if (p->bag) g.eq = true;
        goal = both(v, goal, predicate(v, p, g, i, j));
    }
    assume(v, -goal);
    return true;
}

/* Refuting one proposed bijection is not a bag counterexample. Demand a
   value with different multiplicities in the two concrete slices. */
static bool unequal_bags(const Problem *p, const Model *m) {
    Forall g = p->goal;
    for (int i = g.lo; i < g.hi; ++i) {
        int64_t x = m->z[read_id(p, g.left, i)];
        int count = 0;
        for (int j = g.lo; j < g.hi; ++j) {
            count += m->z[read_id(p, g.left, j)] == x;
            count -= m->z[read_id(p, g.right, j)] == x;
        }
        if (count) return true;
    }
    return false;
}

bool replay(const Problem *p, const Certificate *c) {
    static VC v;
    const Plan *plan = &c->plan;
    const Result *r = &c->conclusion;
    if (plan->induction && (!induction_vc(p, plan->induction, &v) ||
        c->step.verdict != UNSAT || !check(&v, &c->step))) return false;
    if (!ground(p, plan, &v) || !check(&v, r)) return false;
    if (r->verdict == UNSAT) return true;
    /* A model for a subset of instances may violate the original problem. */
    for (int i = 0; i < p->nr; ++i)
        if (plan->instances[i] != domain(p->rule[i])) return false;
    return !p->bag || unequal_bags(p, &r->model);
}
