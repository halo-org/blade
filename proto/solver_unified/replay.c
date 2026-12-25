/* Standalone replay: link the checker and trusted goals, never the solver. */
#include "corpus.h"
#include <stdio.h>

static VC v;
static Result r;
#define READ(p,n) if (fread((p),sizeof(*(p)),(n),stdin)!=(size_t)(n)) return false
static bool replay(bool sat) {
    r.verdict = sat ? SAT : UNSAT;
    if (sat) {
        READ(r.model.bit+1,v.n);
        READ(r.model.value+1,v.nt);
        READ(r.model.z,v.nz);
    } else {
        for (int j=0; j<v.nb; ++j) {
            Cert *c = &r.lemmas[j];
            READ(&c->kind,1);
            if (c->kind==BOUNDS) { READ(c->facts,v.bv[j].formula.n); }
            else if (c->kind==REWRITE) { READ(&c->rule,1); }
            else if (c->kind!=BLAST) return false;
        }
        READ(&r.len,1);
        if (r.len<=0 || r.len>P) return false;
        READ(r.trace,r.len);
    }
    return check(&v,&r);
}

int main(void) {
    for (int i=0; i<VALID+INVALID; ++i) {
        bool mutant = i>=VALID;
        build(&v,mutant ? i-VALID : i,mutant);
        if (!replay(mutant)) { fprintf(stderr,"rejected record %d\n",i); return 1; }
    }
    if (getchar()!=EOF || ferror(stdin)) return 1;
    printf("independent replay: %d proofs and %d concrete models accepted\n",VALID,INVALID);
    return 0;
}
