#include "scale.h"
#include "../../test/isa_x86_64/enc/elf64.h"

/* Linear scan with two reserved scratch registers. Values crossing into
   the loop stay live through its back edge, even after the final textual
   use in its body. Spill slots are disjoint by construction. */
static void allocate(Kernel *f) {
    static const int regs[]={X_DX,X_R8,X_R9,X_R10,X_R11};
    enum { NR=sizeof regs/sizeof *regs };
    unsigned last[VALUES]={0}, busy[NR]={0}, spills=0;
    for (unsigned i=0; i<f->count; ++i) {
        switch (f->op[i]) {
        case M_ADD: case M_MUL: case M_MASK: case M_XOR: case M_ACCUM: case M_PUT:
            last[f->b[i]]=i;
            last[f->a[i]]=i;
            break;
        case M_AT: case M_END: case M_RET: last[f->a[i]]=i; break;
        default: break;
        }
    }
    for (unsigned i=0; i<f->count; ++i) {
        if (f->op[i]>M_FOR) continue;
        if (i<f->loop && last[i]>f->loop && last[i]<f->end) last[i]=f->end;
        unsigned r=0;
        while (r<NR && busy[r]>i) ++r;
        if (r==NR) f->location[i]=(int8_t)-(int)++spills;
        else {
            f->location[i]=(int8_t)regs[r];
            busy[r]=last[i]+1;
        }
    }
    f->frame=(spills*4+15)&~15u;
}

/* Independently replay the summary's upper-bound certificate against
   typed MIR. This direction checks sums by subtraction and products by
   division, never by recomputing a possibly wrapped u32 expression. */
static int replay(const Kernel *f, const uint32_t hi[VALUES]) {
    for (unsigned i=0; i<f->count; ++i) {
        unsigned a=f->a[i], b=f->b[i];
        switch (f->op[i]) {
        case M_CONST: if (hi[i]<f->imm[i]) return 0; break;
        case M_FIELD: if (hi[i]<f->limit[f->imm[i]]) return 0; break;
        case M_ADD: if (hi[i]<hi[a] || hi[i]-hi[a]<hi[b]) return 0; break;
        case M_MUL: if (hi[a] && hi[i]/hi[a]<hi[b]) return 0; break;
        case M_MASK: if (hi[i]<hi[a] && hi[i]<hi[b]) return 0; break;
        case M_XOR: if (hi[i]!=UINT32_MAX) return 0; break;
        case M_AT:
            if (hi[i]!=UINT32_MAX || hi[a]>=f->length) return 0;
            break;
        case M_PUT: if (hi[a]>=f->length) return 0; break;
        case M_INIT: if (hi[i]<f->imm[i]) return 0; break;
        case M_FOR:
            if (!f->trips || hi[i]<f->trips-1 || f->invariant<f->trips ||
                f->decreases<f->trips) return 0;
            break;
        case M_ACCUM:
            if (f->op[a]!=M_INIT || (hi[a]-f->imm[a])/f->trips<hi[b]) return 0;
            break;
        case M_END: break;
        case M_RET: if (hi[a]>f->post) return 0; break;
        default: return 0;
        }
    }
    return 1;
}

/* Each u32 value denotes [0,upper]. Generate and discharge range VCs at
   their MIR sites. Unroll is the independent iteration strategy; summary
   mode replaces repeated transfer by the affine invariant
   acc(k) <= init + k*max_delta, 0<=k<=trips. Lowering excludes any use of
   acc in delta and private-buffer reads are conservatively full-range. */
static int check(Kernel *f, unsigned *total, int unroll) {
    unsigned n=0;
#define VC(test) do { ++n; if (!(test)) return 0; } while (0)
    allocate(f);
    VC(f->limit[0]>=GAIN && f->limit[1]>=OFFSET);
    VC(f->trips>0 && f->trips<=SAMPLES);
    VC(f->invariant>=f->trips);
    VC(f->decreases>=f->trips);
    VC(f->stack>=8+f->frame);
    /* Each MIR op costs one, including the end test. No allocating op. */
    VC(f->steps>=f->count+(f->trips-1)*(f->end-f->loop));
    uint32_t upper[VALUES];
    unsigned iter=0;
    for (unsigned i=0; i<f->count; ++i) {
        unsigned a=f->a[i], b=f->b[i];
        uint64_t v;
        switch (f->op[i]) {
        case M_CONST: case M_INIT: upper[i]=f->imm[i]; break;
        case M_FIELD: upper[i]=f->limit[f->imm[i]]; break;
        case M_FOR: upper[i]=unroll ? 0 : f->trips-1; break;
        case M_AT: VC(upper[a]<f->length); upper[i]=UINT32_MAX; break;
        case M_PUT: VC(upper[a]<f->length); break;
        case M_ADD:
            v=(uint64_t)upper[a]+upper[b];
            VC(v<=UINT32_MAX); upper[i]=(uint32_t)v; break;
        case M_MUL:
            v=(uint64_t)upper[a]*upper[b];
            VC(v<=UINT32_MAX); upper[i]=(uint32_t)v; break;
        case M_MASK: upper[i]=upper[a]<upper[b]?upper[a]:upper[b]; break;
        case M_XOR: upper[i]=UINT32_MAX; break;
        case M_ACCUM:
            v=upper[a]+(uint64_t)upper[b]*(unroll ? 1 : f->trips);
            VC(v<=UINT32_MAX); upper[a]=(uint32_t)v; break;
        case M_END:
            if (unroll && ++iter<f->trips) { upper[a]=iter; i=f->loop; }
            break;
        case M_RET: VC(upper[a]<=f->post); break;
        default: return 0;
        }
    }
#undef VC
    if (!unroll && !replay(f,upper)) return 0;
    *total+=n;
    return 1;
}

int prove(Module *m, int unroll) {
    m->vcs=0;
    for (unsigned i=0; i<m->count; ++i)
        if (!check(&m->fn[i],&m->vcs,unroll)) return 0;
    return 1;
}
