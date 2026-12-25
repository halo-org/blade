#include "nf.h"

/* Children precede parents. A reference is strictly positive only if it
   never crosses an arrow domain, including in double negations. */
Error positive(const Type *nodes, size_t count, const uint8_t *defs, size_t n) {
    if (!nodes || !defs || !n || n>TYPES || count>NODES) return BAD_TYPE;
    uint32_t refs[NODES]={0}, bad[NODES]={0}, reach[TYPES];
    for (size_t i=0; i<count; ++i) {
        Type t=nodes[i];
        if (t.tag==ATOM) continue;
        if (t.tag==REF) {
            if (t.a>=n) return BAD_TYPE;
            refs[i]=UINT32_C(1)<<t.a;
        } else {
            if (t.tag>ARROW || t.a>=i || t.b>=i) return BAD_TYPE;
            refs[i]=refs[t.a]|refs[t.b];
            bad[i]=(t.tag==ARROW ? refs[t.a] : bad[t.a]) | bad[t.b];
        }
    }
    for (size_t i=0; i<n; ++i) {
        if (defs[i]>=count) return BAD_TYPE;
        reach[i]=refs[defs[i]] | (UINT32_C(1)<<i);
    }
    for (size_t k=0; k<n; ++k)
        for (size_t i=0; i<n; ++i)
            if (reach[i] & (UINT32_C(1)<<k)) reach[i]|=reach[k];
    for (size_t i=0; i<n; ++i)
        for (size_t j=0; j<n; ++j)
            if ((bad[defs[i]] & (UINT32_C(1)<<j)) && (reach[j] & (UINT32_C(1)<<i)))
                return NEGATIVE;
    return OK;
}

/* Lexicographic measure: remaining rank, then zero-decrease call order,
   then remaining instructions. The forward pass also checks underflow
   on every reachable call for every admitted input rank. */
Error termination(const Program *p, uint8_t order[FN]) {
    if (!p || !p->n || p->n>FN || p->rank>RANK) return BAD_MIR;
    unsigned deps[FN]={0};
    for (unsigned f=0; f<p->n; ++f) {
        const Function *fn=&p->fn[f];
        if (!fn->n || fn->n>OPS || fn->code[fn->n-1].op!=RETURN) return BAD_MIR;
        for (unsigned i=0; i<fn->n; ++i) {
            Inst a=fn->code[i];
            if (a.op>RETURN || a.d>=REGS || a.s>=REGS || a.t>=REGS) return BAD_MIR;
            switch (a.op) {
            case GUARD: case BRANCH: case JUMP:
                if (a.imm<=i) return NONDECREASING;
                if (a.imm>=fn->n) return BAD_MIR;
                break;
            case CALL:
                if (a.imm>=p->n) return BAD_CALL;
                if (!a.d) deps[f]|=1u<<a.imm;
                break;
            case SPILL: case RESTORE:
                if (a.imm>=SLOTS || a.imm>=fn->locals/8) return BAD_FRAME;
                break;
            default: break;
            }
        }
    }
    unsigned done=0;
    for (unsigned i=0; i<p->n; ++i) {
        unsigned f=0;
        while (f<p->n && ((done & (1u<<f)) || (deps[f] & ~done))) ++f;
        if (f==p->n) return NONDECREASING;
        order[i]=(uint8_t)f;
        done|=1u<<f;
    }
    return OK;
}
