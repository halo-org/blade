#include "quant.h"

/* Trigger matching modulo read-over-write and equalities from instances.
   Roots are canonical cell IDs, including aliases between array versions. */
typedef struct {
    int parent[Z];
    bool observed[Z];
} Classes;

static int root(Classes *e, int k) {
    while (e->parent[k] != k) k = e->parent[k];
    return k;
}

static void match(const Problem *p, Plan *plan) {
    Classes e = {0};
    Forall g = p->goal;
    for (int i = 1; i <= p->arrays * p->width; ++i) e.parent[i] = i;
    for (int i = g.lo; i < g.hi; ++i) {
        e.observed[read_id(p, g.left, i)] = true;
        e.observed[read_id(p, g.right, i)] = true;
    }
    bool change;
    do {
        change = false;
        for (int j = 0; j < p->nr; ++j) {
            if (plan->induction == j+1) continue;
            Forall f = p->rule[j];
            for (int i = f.lo; i < f.hi; ++i) {
                if (plan->instances[j] & (1u << i)) continue;
                int x = root(&e, read_id(p, f.left, i));
                if (!e.observed[x]) continue;
                int y = root(&e, read_id(p, f.right, i));
                if (f.eq) e.parent[y] = x;
                else e.observed[y] = true;
                plan->instances[j] |= 1u << i;
                change = true;
            }
        }
    } while (change);
}

/* Match unchanged cells before filling holes: a destructive copy then
   exposes the missing element directly to the model finder. */
static void permute(const Problem *p, Plan *plan) {
    Forall g = p->goal;
    uint32_t free = domain(g);
    for (int i = g.lo; i < g.hi; ++i) {
        plan->image[i] = -1;
        for (int j = g.lo; j < g.hi; ++j) {
            if ((free & (1u << j)) && read_id(p,g.left,i) == read_id(p,g.right,j)) {
                plan->image[i] = j;
                free ^= 1u << j;
                break;
            }
        }
    }
    for (int i = g.lo; i < g.hi; ++i) if (plan->image[i] < 0) {
        int j = 0;
        while (!(free & (1u << j))) ++j;
        plan->image[i] = j;
        free ^= 1u << j;
    }
}

static int induct(const Problem *p, VC *v, Result *step) {
    Forall g = p->goal;
    if (p->bag || g.hi != g.lo+1) return 0;
    for (int i = 0; i < p->nr; ++i) {
        Forall f = p->rule[i];
        if (!induction_vc(p, i+1, v)) continue;
        int a = f.left.offset ? f.hi-1 : f.lo, b = f.left.offset ? f.lo : f.hi-1;
        if (f.hi - f.lo < 2 || read_id(p, f.left, a) != read_id(p, g.left, g.lo)
            || read_id(p, f.right, b) != read_id(p, g.right, g.lo)) continue;
        solve(v, step);
        if (step->verdict == UNSAT) return i+1;
    }
    return 0;
}

int discharge(const Problem *p, Certificate *c) {
    static VC v;
    Plan *plan = &c->plan;
    *plan = (Plan){0};
    if (p->bag) permute(p, plan);
    plan->induction = induct(p, &v, &c->step);
    match(p, plan);
    Result *r = &c->conclusion;
    if (ground(p, plan, &v)) {
        solve(&v, r);
        if (replay(p, c)) return r->verdict;
    }
    /* Countermodel completion, or fallback for insufficient triggers. */
    plan->induction = 0;
    for (int i = 0; i < p->nr; ++i) plan->instances[i] = domain(p->rule[i]);
    if (!ground(p, plan, &v)) return UNKNOWN;
    solve(&v, r);
    return replay(p, c) ? r->verdict : UNKNOWN;
}
