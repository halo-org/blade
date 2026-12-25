// Interoperate with the original solver; never link it into the checker.
#include "kernel.h"
#include <stdio.h>
#include <stdlib.h>
#define AND T_AND
#define XOR T_XOR
#define EQ T_EQ
#define RES T_RES
#define FARKAS T_FARKAS
#define READ T_READ
#define CONG T_CONG
#define Term T_Term
#define Word T_Word
#include "blade.h"
#undef Term
void build(VC *, int, bool);
static VC v;
static Result r;
static Circuit circuit;
static Replay arena;

static void import(void) {
    if (v.n > BVARS || v.nt > TERMS || v.nh > HT) abort();
    circuit.n=v.n; circuit.nt=v.nt; circuit.nh=v.nh;
    for (int i=1; i<=v.n; ++i) {
        Node t=v.node[i];
        circuit.gate[i]=(Gate){t.op,t.x,t.y,t.k};
    }
    for (int i=1; i<=v.nt; ++i) {
        T_Term t=v.term[i];
        circuit.term[i]=(Term){t.f,t.x,t.y,t.guard};
    }
    for (int i=0; i<v.nh; ++i) circuit.hyp[i]=v.hyp[i];
}

int main(void) {
    size_t steps = 0;
    for (int id=0; id<100; ++id) {
        build(&v,id,false);
        solve(&v,&r);
        import();
        size_t n=refute(&circuit,r.trace,r.len,&arena);
        if (r.verdict != UNSAT || !n) {
            fprintf(stderr,"failed T20 case %d length %d\n",id,r.len);
            return 1;
        }
        steps+=n;
        build(&v,id,true);
        import();
        if (refute(&circuit,r.trace,r.len,&arena)) {
            fprintf(stderr,"accepted mutant %d\n",id);
            return 1;
        }
    }
    printf("T20: 100 refutations accepted, %zu records, 100 mutants rejected\n",steps);
}
