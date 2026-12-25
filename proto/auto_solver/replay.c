/* Standalone replay of bench.c's fixed-order native stream. No solve.c. */
#include "blade.h"
#include <stdio.h>

void build(VC *, int id, bool bug);
static VC v;
static Result r;

int main(void) {
    for (int id = 0; id < 100; ++id) {
        build(&v,id,false);
        r.verdict = UNSAT;
        if (fread(&r.len,sizeof(int),1,stdin) != 1 || r.len <= 0 || r.len > P ||
            fread(r.trace,sizeof(int),r.len,stdin) != (size_t)r.len || !check(&v,&r)) {
            fprintf(stderr,"rejected proof %d\n",id);
            return 1;
        }
        build(&v,id,true);
        r.verdict = SAT;
        if (fread(&r.model,sizeof(Model),1,stdin) != 1 || !check(&v,&r)) {
            fprintf(stderr,"rejected model %d\n",id);
            return 1;
        }
    }
    if (getchar() != EOF || ferror(stdin)) return 1;
    puts("independent replay: 100 proofs and 100 counterexamples accepted");
    return 0;
}
