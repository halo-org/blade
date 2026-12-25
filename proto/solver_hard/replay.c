#include "hard.h"
#include <inttypes.h>
#include <string.h>

// Print only primary inputs, not solver assignments to internal gates.
static void show(const Goal *g, const Proof *p) {
    const Model *m=&p->cert.conclusion.model;
    if (g->tag==COUNT) {
        printf(" page=%u bitmap=0x%016"PRIx64,p->count.selector,p->count.before);
    } else if (g->tag==QUANTIFIED) {
        for (int a=0; a<g->quant.arrays; ++a) {
            printf(" a%d=[",a);
            for (int j=0; j<g->quant.width; ++j)
                printf("%s%"PRId64,j ? "," : "",m->z[g->quant.cell[a][j]]);
            putchar(']');
        }
    } else {
        uint64_t bits=0;
        int n=0;
        for (int j=2; j<=g->vc.n; ++j) {
            if (g->vc.node[j].op!=INPUT) continue;
            bits|=(uint64_t)m->bit[j]<<n;
            if (++n==64) { printf(" %016"PRIx64,bits); bits=0; n=0; }
        }
        if (n) printf(" %016"PRIx64,bits);
    }
    putchar('\n');
}

int main(int argc, char **argv) {
    static Proof p;
    static Goal g;
    bool models=argc==2 && !strcmp(argv[1],"--models");
    unsigned checked=0;
    for (int i=0; i<TOTAL; ++i) {
        build(&g,i);
        if (!transfer(stdin,&g,&p,false) || !verify(&g,&p) ||
            p.cert.conclusion.verdict!=(i<VALID ? UNSAT : SAT)) {
            fprintf(stderr,"rejected %d %s\n",i,label(i));
            return 1;
        }
        ++checked;
        if (models && i>=VALID) { printf("%s",label(i)); show(&g,&p); }
    }
    if (getchar()!=EOF || ferror(stdin)) return 1;
    printf("cert_verified_pct=%.2f (%u/%d, independent replay)\n",100.0*checked/TOTAL,checked,TOTAL);
    return 0;
}
