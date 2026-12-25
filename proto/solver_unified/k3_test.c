#include "corpus.h"
#include "k3.h"
#include <stdio.h>
#include <stdlib.h>

bool k3_statement(const VC *, K3Goal *);
size_t k3_export(const VC *, const Result *, uint8_t *, size_t);
static VC v;
static Result r;
static void confirm(void) {
    K3Goal g;
    K3Arena a;
    uint8_t tape[1024];
    if (!k3_statement(&v,&g)) abort();
    solve(&v,&r);
    size_t n=k3_export(&v,&r,tape,sizeof(tape));
    if (!n || !k3_check(&g,tape,n,&a) || k3_export(&v,&r,tape,n-1)) abort();
    tape[n-1]^=1;
    if (k3_check(&g,tape,n,&a)) abort();
}
int main(void) {
    for (int i=0; i<10; ++i) { build(&v,i,false); confirm(); }
    for (int i=0; i<4; ++i) {
        init(&v);
        int a=input(&v), b=input(&v);
        for (int j=0; j<4; ++j) {
            int k=j^i;
            assume(&v,either(&v,k&1?a:-a,k&2?b:-b));
        }
        confirm();
    }
    puts("T19 K3 bytecode: 10 root Farkas and 4 CDCL proofs accepted, 14 mutants rejected");
    return 0;
}
