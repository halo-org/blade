#include "quant.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

static Certificate c;
static VC v;
static void demand(bool ok) { if (!ok) abort(); }

static void corrupt(void) {
    Problem p;
    for (int id = 0; id < 40; ++id) {
        example(&p,id);
        demand(discharge(&p,&c) == (id < 30 ? UNSAT : SAT));
        demand(replay(&p,&c));
        c.plan.instances[0] |= 1u << 31;
        demand(!replay(&p,&c));
        c.plan.instances[0] &= ~(1u << 31);
        if (id < 30) c.conclusion.trace[0] = INT_MIN;
        else c.conclusion.model.z[0] = 1;
        demand(!replay(&p,&c));
    }
    example(&p,8);
    demand(discharge(&p,&c) == UNSAT && c.plan.induction == 1);
    c.step.trace[0] = -1;
    demand(!replay(&p,&c));
    c.plan.induction = INT_MAX;
    demand(!replay(&p,&c));

    /* Re-prove ground obligations under a lying plan: the checker must
       reject even a correct T20 certificate for the wrong statement. */
    example(&p,4);
    demand(discharge(&p,&c) == UNSAT);
    c.plan.image[p.goal.lo] = c.plan.image[p.goal.lo+1];
    demand(!replay(&p,&c));
    for (int i = 0; i < WIDTH; ++i) c.plan.image[i] = i;
    demand(ground(&p,&c.plan,&v));
    solve(&v,&c.conclusion);
    demand(c.conclusion.verdict == SAT && !replay(&p,&c));
    example(&p,6);
    demand(discharge(&p,&c) == UNSAT);
    for (int i = 0; i < 3; ++i) demand(c.plan.instances[i] == domain(p.goal));
    c.plan = (Plan){0};
    demand(ground(&p,&c.plan,&v));
    solve(&v,&c.conclusion);
    demand(c.conclusion.verdict == SAT && !replay(&p,&c));
}

static uint32_t seed = 37;
static unsigned pick(unsigned n) {
    seed = 1664525u * seed + 1013904223u;
    return (seed >> 8) % n;
}

static bool holds(const Problem *p, Forall q, unsigned bits) {
    for (int i = q.lo; i < q.hi; ++i) {
        int x = (bits >> (read_id(p,q.left,i)-1)) & 1;
        int y = (bits >> (read_id(p,q.right,i)-1)) & 1;
        if (q.eq ? x != y : x > y) return false;
    }
    return true;
}

/* Thresholding an integer countermodel at a violated order pair preserves
   all zero-offset equalities and inequalities; two values suffice here. */
static void differential(void) {
    for (int j = 0; j < 256; ++j) {
        Problem p = {.arrays = 2, .width = 3 + pick(3), .nr = 1 + pick(5)};
        for (int i = 0; i < p.width; ++i) {
            p.cell[0][i] = i+1;
            p.cell[1][i] = i+p.width+1;
        }
        for (int i = 0; i <= p.nr; ++i) {
            int lo = pick(p.width), hi = lo + pick(p.width-lo);
            Forall q = {lo,hi,{pick(2),pick(2)},{pick(2),pick(2)},0,pick(2)};
            if (i == p.nr) p.goal = q;
            else p.rule[i] = q;
        }
        int expected = UNSAT;
        for (unsigned bits = 0; bits < (1u << (2*p.width)); ++bits) {
            if (holds(&p,p.goal,bits)) continue;
            bool possible = true;
            for (int i = 0; i < p.nr; ++i) possible &= holds(&p,p.rule[i],bits);
            if (possible) { expected = SAT; break; }
        }
        demand(discharge(&p,&c) == expected);
        demand(replay(&p,&c));
    }
}

int main(void) {
    corrupt();
    differential();
    puts("plan, trace and countermodel tampering rejected; 256 differential cases passed");
}
