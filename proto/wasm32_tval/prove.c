/* The untrusted producer recovers block boundaries by following structured
   branches. It proposes a schedule in MIR order, not a re-encoding of bytes. */
#include "mir.h"
#include <string.h>

static Module wasm;
static unsigned start(const Function *f, unsigned pc) {
    while (pc<f->n) {
        unsigned op=f->code[pc].op;
        if (op!=BLOCK && op!=LOOP && op!=END && op!=NOP) break;
        ++pc;
    }
    return pc;
}

size_t derive(const Mir *m, const uint8_t *p, size_t n, Proof *proof) {
    if (!m->nb || m->nb>BLOCKS || m->n>ROWS || !decode(&wasm,p,n)) return 0;
    const Function *f=&wasm.fn[0];
    memset(proof,0,sizeof(*proof));
    unsigned queue[BLOCKS]={0}, head=0, end=1;
    proof->pc[0]=start(f,1);
    while (head<end) {
        unsigned b=queue[head++], pc=proof->pc[b];
        const Basic *block=&m->block[b];
        if (block->first>m->n || block->count>m->n-block->first) return 0;
        unsigned row=0;
        for (; pc<f->n; ++pc) {
            unsigned op=f->code[pc].op;
            if (op==BR || op==BR_IF || op==RET) break;
            if (op==GET || op==SET || op==TEE || op==NOP) continue;
            if (row>=block->count) return 0;
            proof->pc[m->nb+block->first+row++]=pc;
        }
        if (pc>=f->n || row!=block->count || block->term!=f->code[pc].op) return 0;
        if (block->term==RET) continue;
        const Instr *label=&f->code[f->code[pc].target[0]];
        unsigned dest=label->op==LOOP ? f->code[pc].target[0]+1 : label->end+1;
        for (int edge=0; edge<1+(block->term==BR_IF); ++edge) {
            unsigned to=edge ? block->no : block->yes;
            if (to>=m->nb) return 0;
            unsigned next=start(f,edge ? pc+1 : dest);
            if (!proof->pc[to]) { proof->pc[to]=next; queue[end++]=to; }
            if (proof->pc[to]!=next) return 0;
        }
    }
    return end==m->nb ? (m->nb+m->n)*sizeof(uint16_t) : 0;
}
