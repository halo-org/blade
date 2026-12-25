#include "hard.h"

// An OR/clear update is affine in the old bitmap's individual bits. The
// extremal maps suffice to find a witness if any changed bit is unconstrained.
static int population(const Population *pop, CountCert *proof) {
    for (unsigned i = 0; i < pop->n; ++i) {
        Effect e = pop->cases[i];
        if (e.occupied & e.vacant) continue;
        uint64_t set = e.set & ~e.clear;
        uint64_t touched = set | e.clear;
        uint64_t before = e.occupied;
        int total = 0;
        for (int j = 0; j < 64; ++j) {
            int value = (int)((set >> j) & 1) - (int)(((before & touched) >> j) & 1);
            proof->contribution[i][j] = value;
            total += value;
        }
        uint64_t unconstrained = touched & ~(e.vacant | e.occupied);
        if (total != e.delta || unconstrained) {
            proof->selector = i;
            proof->before = total != e.delta ? before : before | unconstrained;
            return SAT;
        }
    }
    return UNSAT;
}

// Search for a universally valid affine identity over wrapping words. Use
// three basis evaluations to construct a candidate; the checker must still
// establish the affine expansion for every intermediate expression.
static bool affine(const VC *v, Proof *p) {
    if (v->nb!=1 || v->nh!=1 || v->hyp[0]>=0 || v->node[-v->hyp[0]].op!=PRED) return false;
    const BV *b=&v->bv[0].formula;
    Expr goal=b->code[b->n-1];
    if (goal.op!=EQ || b->w!=64) return false;
    uint64_t values[CAP][3];
    for (unsigned i=0; i+1<b->n; ++i) {
        Expr e=b->code[i];
        for (int j=0; j<3; ++j) {
            uint64_t *x=&values[i][j];
            switch (e.op) {
            case X: *x=j==1; break;
            case Y: *x=j==2; break;
            case LITERAL: *x=e.imm; break;
            case ADD: *x=values[e.a][j]+values[e.b][j]; break;
            case SUB: *x=values[e.a][j]-values[e.b][j]; break;
            case MUL:
                if (b->code[e.b].op!=LITERAL) return false;
                *x=values[e.a][j]*values[e.b][j]; break;
            default: return false;
            }
            p->coeff[i][j]=j ? *x-values[i][0] : *x;
        }
    }
    for (int j=0; j<3; ++j)
        if (values[goal.a][j]!=values[goal.b][j]) return false;
    return true;
}

int prove(const Goal *g, Proof *p) {
    Result *r = &p->cert.conclusion;
    p->affine=0;
    switch (g->tag) {
    case GROUND:
        if (affine(&g->vc,p)) { p->affine=1; r->verdict=UNSAT; }
        else solve(&g->vc,r);
        break;
    case QUANTIFIED: {
        int verdict=discharge(&g->quant,&p->cert);
        if (verdict!=SAT) return verdict;
        // Difference constraints admit translation. Shift an integer witness
        // into the concrete unsigned key domain and recheck all instances.
        int64_t *cells=r->model.z, min=cells[1];
        int n=g->quant.width*g->quant.arrays;
        for (int i=2; i<=n; ++i) if (cells[i]<min) min=cells[i];
        for (int i=1; i<=n; ++i) cells[i]-=min;
        break;
    }
    case COUNT: r->verdict = population(&g->pop,&p->count); break;
    }
    return r->verdict;
}
