/* Export the fragment representable in T19's original 32-atom arena.
   K3 checks the emitted bytecode against a goal built only from the input
   VC. No theory clause from the solver can become a K3 hypothesis. */
#include "blade.h"
#include "k3.h"
#include <stdlib.h>

static K3Goal *goal;
static bool full;
static void hypothesis(int n, const int *a) {
    if (goal->hyps == K3_MAX) { full = true; return; }
    K3Clause *c = &goal->hyp[goal->hyps++];
    for (int i=0; i<n; ++i) {
        uint32_t bit = UINT32_C(1) << (abs(a[i])-1);
        if (a[i]<0) c->neg |= bit; else c->pos |= bit;
    }
}

bool k3_statement(const VC *v, K3Goal *g) {
    if (v->n>K3_MAX || v->nz>2*K3_DIM+1) return false;
    *g=(K3Goal){.atoms=v->n};
    for (int i=1; i<=v->n; ++i) {
        Node a=v->node[i];
        K3Atom *atom=&g->atom[i-1];
        atom->op=K3_PROP;
        if (a.op==DIFF) {
            atom->op=K3_GE;
            atom->linear[0]=a.k;
            if (a.x) --atom->linear[a.x];
            if (a.y) ++atom->linear[a.y];
        }
    }
    goal=g; full=false;
    axioms(v,hypothesis);
    return !full;
}

/* The hypothesis and learned-clause namespaces are contiguous in T20.
   K3 addresses them with separate HYP and LOAD instructions. */
static void push(uint8_t *out, int id, int hyps) {
    out[0] = id<=hyps ? K3_HYP : K3_LOAD;
    out[1] = id-1-(id<=hyps ? 0 : hyps);
}

size_t k3_export(const VC *v, const Result *r, uint8_t *out, size_t cap) {
    K3Goal g;
    if (!k3_statement(v,&g) || r->verdict!=UNSAT || !check(v,r)) return 0;
    const int *t=r->trace;
    size_t n=0;
    if (t[0]==FARKAS) {
        /* A root contradiction from asserted unit inequalities. */
        int k=0;
        for (int i=1; t[i]; ++i) {
            int j=0;
            uint32_t b=UINT32_C(1)<<(abs(t[i])-1);
            while (j<g.hyps && (g.hyp[j].pos!=(t[i]>0?b:0) || g.hyp[j].neg!=(t[i]<0?b:0))) ++j;
            if (j==g.hyps || ++k>K3_STACK || n+2>cap) return 0;
            out[n++]=K3_HYP; out[n++]=j;
        }
        if (n+3+k>cap) return 0;
        out[n++]=K3_FARKAS; out[n++]=K3_FALSE; out[n++]=k;
        while (k--) out[n++]=1;
        return n;
    }
    int saved=0;
    for (int i=0; i<r->len;) {
        if (t[i++]!=RES) return 0;
        int conflict=t[i++], first=i;
        while (t[i]) i+=2;
        if ((i-first)/2>=K3_STACK || n+2+2*(i-first)>cap) return 0;
        /* K3 requires the positive occurrence below the negative one.
           Preload right-to-left whenever the reason is positive. */
        for (int j=i-2; j>=first; j-=2) if (t[j]>0) {
            push(out+n,t[j+1],g.hyps); n+=2;
        }
        push(out+n,conflict,g.hyps); n+=2;
        for (int j=first; j<i; j+=2) {
            if (t[j]<0) { push(out+n,t[j+1],g.hyps); n+=2; }
            out[n++]=K3_RES; out[n++]=abs(t[j])-1;
        }
        if (++i<r->len) {
            if (++saved>K3_STACK || n==cap) return 0;
            out[n++]=K3_SAVE;
        }
    }
    return n;
}
