#include "nf.h"
#include <string.h>

/* Dependencies, not a single invocation's secret mask. A callee's sinks
   and outputs are substituted at each call, including flows via flags. */
enum { PRIVATE = 1u << REGS };

static uint32_t map(uint32_t deps, const Flow *before) {
    if (!(deps & (PRIVATE-1))) return deps;
    uint32_t r=deps & PRIVATE;
    for (unsigned i=0; i<REGS; ++i) if (deps & (1u<<i)) r|=before->r[i];
    return r;
}

static void join(Scratch *m, unsigned pc, const Flow *state) {
    Flow *dst=&m->at[pc];
    if (!m->reachable[pc]) {
        *dst=*state;
        m->reachable[pc]=1;
        return;
    }
    for (unsigned i=0; i<REGS; ++i) dst->r[i]|=state->r[i];
    for (unsigned i=0; i<SLOTS; ++i) dst->local[i]|=state->local[i];
}

Error taint(const Function *fn, unsigned id, unsigned rank, Scratch *mem) {
    Transfer *t=&mem->table[rank][id].flow;
    *t=(Transfer){0};
    memset(mem->reachable,0,fn->n);
    mem->reachable[0]=1;
    for (unsigned i=0; i<REGS; ++i) mem->at[0].r[i]=1u<<i;
    for (unsigned i=0; i<SLOTS; ++i) mem->at[0].local[i]=PRIVATE;
    for (unsigned pc=0; pc<fn->n; ++pc) {
        if (!mem->reachable[pc]) continue;
        Flow state=mem->at[pc];
        uint32_t *r=state.r;
        Inst a=fn->code[pc];
        unsigned next=pc+1;
        switch (a.op) {
        case LITERAL: r[a.d]=0; break;
        case COPY: r[a.d]=r[a.s]; break;
        case BIN: r[a.d]|=r[a.s]; r[FLAGS]=r[a.d]; break;
        case ZERO: r[a.d]=0; r[FLAGS]=0; break;
        case COMPARE: r[FLAGS]=r[a.d]|r[a.s]; break;
        case SELECT: r[a.d]|=r[a.s]|r[FLAGS]; break;
        case LOAD: t->address|=r[a.s]|r[a.t]; r[a.d]=PRIVATE; break;
        case DIVIDE:
            t->divide|=r[AX]|r[DX]|r[a.s];
            r[DX]|=r[AX]|r[a.s]; r[AX]=r[DX]; r[FLAGS]=PRIVATE;
            break;
        case SPILL: state.local[a.imm]=r[a.d]; break;
        case RESTORE: r[a.d]=state.local[a.imm]; break;
        case GUARD: if (rank<a.d) next=a.imm; break;
        case BRANCH: t->branch|=r[FLAGS]; join(mem,a.imm,&state); break;
        case JUMP: next=a.imm; break;
        case CALL: {
            if (a.d>rank) return UNBOUNDED;
            const Transfer *callee=&mem->table[rank-a.d][a.imm].flow;
            t->branch|=map(callee->branch,&state);
            t->address|=map(callee->address,&state);
            t->divide|=map(callee->divide,&state);
            const Flow *before=&mem->at[pc];
            for (unsigned i=0; i<REGS; ++i) {
                uint32_t deps=callee->out[i];
                if (deps!=(1u<<i)) r[i]=map(deps,before);
            }
            break;
        }
        case RETURN:
            for (unsigned i=0; i<REGS; ++i) t->out[i]|=r[i];
            continue;
        default: break;
        }
        join(mem,next,&state);
    }
    uint32_t secret=fn->secret | PRIVATE | (1u<<FLAGS);
    if (t->branch & secret) return SECRET_BRANCH;
    if (t->address & secret) return SECRET_ADDRESS;
    if (t->divide & secret) return SECRET_DIVIDE;
    return OK;
}
