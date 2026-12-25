#include "hard.h"

// Independent local proof rule: the signed difference of each output bit
// and input bit must be constant for BOTH allowed assignments. Summation
// is exact over the integers, not a wrapping machine popcount identity.
static bool contributions(const Population *pop, const CountCert *c) {
    for (unsigned i = 0; i < pop->n; ++i) {
        Effect e = pop->cases[i];
        if (e.occupied & e.vacant) continue;
        int sum = 0;
        for (int j = 0; j < 64; ++j) {
            uint64_t mask = UINT64_C(1) << j;
            int d = c->contribution[i][j];
            for (int bit = 0; bit < 2; ++bit) {
                if (mask & (bit ? e.vacant : e.occupied)) continue;
                int after = (e.clear & mask) ? 0 : (e.set & mask) ? 1 : bit;
                if (after - bit != d) return false;
            }
            sum += d;
        }
        if (sum != e.delta) return false;
    }
    return true;
}

// No sample-based inference here. Check the coefficients of 1, x, y in
// Z/(2^64) by induction over the expression DAG; reject nonlinear steps.
static bool identity(const VC *v, const Proof *p) {
    if (v->nb!=1 || v->nh!=1 || v->hyp[0]>=0) return false;
    Node atom=v->node[-v->hyp[0]];
    if (atom.op!=PRED || atom.x!=0) return false;
    const BV *b=&v->bv[0].formula;
    if (b->w!=64 || !well_formed(b)) return false;
    Expr goal=b->code[b->n-1];
    if (goal.op!=EQ) return false;
    const uint64_t (*c)[3]=p->coeff;
    for (unsigned i=0; i+1<b->n; ++i) {
        Expr e=b->code[i];
        for (int j=0; j<3; ++j) {
            uint64_t need;
            if (e.op==LITERAL) need=j ? 0 : e.imm;
            else if (e.op==X || e.op==Y) need=j==(e.op==X ? 1 : 2);
            else if (e.op==ADD) need=c[e.a][j]+c[e.b][j];
            else if (e.op==SUB) need=c[e.a][j]-c[e.b][j];
            else if (e.op==MUL && b->code[e.b].op==LITERAL) need=c[e.a][j]*b->code[e.b].imm;
            else return false;
            if (c[i][j]!=need) return false;
        }
    }
    for (int j=0; j<3; ++j) if (c[goal.a][j]!=c[goal.b][j]) return false;
    return true;
}

bool verify(const Goal *g, const Proof *p) {
    const Result *r = &p->cert.conclusion;
    if (p->affine) return p->affine==1 && g->tag==GROUND && r->verdict==UNSAT && identity(&g->vc,p);
    if (g->tag==QUANTIFIED && r->verdict==SAT) {
        for (int i=1; i<=g->quant.width*g->quant.arrays; ++i)
            if (r->model.z[i]<0 || r->model.z[i]>UINT32_MAX) return false;
    }
    if (g->tag == GROUND) return check(&g->vc,r);
    if (g->tag == QUANTIFIED) return replay(&g->quant,&p->cert);
    const CountCert *c = &p->count;
    if (r->verdict == UNSAT) return contributions(&g->pop,c);
    if (r->verdict != SAT || c->selector >= g->pop.n) return false;
    Effect e = g->pop.cases[c->selector];
    uint64_t x = c->before, y = (x | e.set) & ~e.clear;
    if ((x & e.vacant) || (x & e.occupied) != e.occupied) return false;
    return __builtin_popcountll(y) - __builtin_popcountll(x) != e.delta;
}

// The caller supplies a trusted VC. All message dimensions are bounded by
// that VC or the trace arena. Models omit unused memory and derived nodes
// are re-evaluated in the standalone checker.
#define IO(ptr,n) do { size_t bytes = sizeof(*(ptr))*(n); \
    if ((write ? fwrite((ptr),1,bytes,f) : fread((ptr),1,bytes,f)) != bytes) return false; \
} while (0)

static bool result(FILE *f, const VC *v, Result *r, bool write) {
    IO(&r->verdict,1);
    if (r->verdict == SAT) {
        IO(r->model.z,v->nz);
        IO(r->model.bit+1,v->n);
        IO(r->model.value+1,v->nt);
        return true;
    }
    if (r->verdict != UNSAT) return false;
    for (int i = 0; i < v->nb; ++i) {
        Cert *c = &r->lemmas[i];
        IO(&c->kind,1);
        if (c->kind == BOUNDS) IO(c->facts,v->bv[i].formula.n);
        else if (c->kind == REWRITE) IO(&c->rule,1);
        else if (c->kind != BLAST) return false;
    }
    IO(&r->len,1);
    if (r->len <= 0 || r->len > P) return false;
    IO(r->trace,r->len);
    return true;
}

bool transfer(FILE *f, const Goal *g, Proof *p, bool write) {
    static VC vc;
    Certificate *c = &p->cert;
    IO(&p->affine,1);
    if (p->affine) {
        if (p->affine!=1 || g->tag!=GROUND || g->vc.nb!=1) return false;
        c->conclusion.verdict=UNSAT;
        IO(p->coeff,g->vc.bv[0].formula.n-1);
        return true;
    }
    if (g->tag == GROUND) return result(f,&g->vc,&c->conclusion,write);
    if (g->tag == COUNT) {
        IO(&c->conclusion.verdict,1);
        if (c->conclusion.verdict == SAT) {
            IO(&p->count.selector,1);
            IO(&p->count.before,1);
        } else if (c->conclusion.verdict == UNSAT) IO(p->count.contribution,g->pop.n);
        else return false;
        return true;
    }
    IO(&c->plan,1);
    if (c->plan.induction && (!induction_vc(&g->quant,c->plan.induction,&vc) ||
        !result(f,&vc,&c->step,write))) return false;
    return ground(&g->quant,&c->plan,&vc) && result(f,&vc,&c->conclusion,write);
}
