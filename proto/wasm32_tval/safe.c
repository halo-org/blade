/* Check inductive unsigned interval invariants. Never assume the asserted
   bounds at a loop body without checking every incoming edge. Arithmetic
   that may wrap loses precision; addresses include a nonwrapping offset. */
#include "mir.h"
#define NEED(x) do { if (!(x)) return false; } while (0)

static bool contains(Range outer, Range inner) {
    return outer.lo<=inner.lo && inner.hi<=outer.hi;
}

static Range top(unsigned type) {
    return (Range){0,type==I32 ? UINT32_MAX : UINT64_MAX};
}

static bool transfer(Row e, Range *r, unsigned dst, unsigned bytes) {
    Range a=r[e.a], b=r[e.b], out=top(I32);
    switch (e.op) {
    case CONST: case CONST64: out=(Range){e.imm,e.imm}; break;
    case ADD:
        if (a.hi<=UINT32_MAX && b.hi<=UINT32_MAX-a.hi)
            out=(Range){a.lo+b.lo,a.hi+b.hi};
        break;
    case SUB:
        if (a.lo>=b.hi && a.hi<=UINT32_MAX) out=(Range){a.lo-b.hi,a.hi-b.lo};
        break;
    case MUL:
        if (!a.hi || b.hi<=UINT32_MAX/a.hi) out=(Range){a.lo*b.lo,a.hi*b.hi};
        break;
    case AND32: out.hi=a.hi<b.hi ? a.hi : b.hi; break;
    case XOR32: case ROTR: break;
    case GEU: case GES: case LTU: case EQZ: out.hi=1; break;
    case LOAD32: case LOAD8: case STORE32: case VLOAD: case VSTORE: {
        unsigned width=e.op==LOAD8 ? 1 : e.op>=SIMD ? 16 : 4;
        NEED(bytes>=width && e.imm<=bytes-width && a.hi<=bytes-width-e.imm);
        if (e.op==LOAD8) out.hi=255;
        if (e.op==VLOAD) out=top(V128);
        break;
    }
    case ADD4: out=top(V128); break;
    case DIVS: case DIVU: case DIVS64: case DIVU64: {
        out=top(e.op>=DIVS64 ? I64 : I32);
        uint64_t min=(out.hi>>1)+1;
        NEED(b.lo>0);
        if (e.op==DIVS || e.op==DIVS64)
            NEED(a.hi<min || a.lo>min || b.hi<out.hi);
        break;
    }
    default: return false;
    }
    r[dst]=out;
    return true;
}

static bool edge(const Mir *m, const Basic *src, unsigned to, const Range *env, bool taken) {
    NEED(to<m->nb);
    unsigned id=0;
    Range refined={0};
    if (src->term==BR_IF && src->arg>m->slots) {
        Row test=m->row[src->arg-1-m->slots];
        id=test.a;
        refined=env[id];
        if (test.op==EQZ) {
            if (taken) refined.hi=0;
            else if (!refined.lo) refined.lo=1;
        } else if (test.op==GEU || test.op==LTU) {
            Range rhs=env[test.b];
            if (taken==(test.op==GEU)) {
                if (refined.lo<rhs.lo) refined.lo=rhs.lo;
            } else {
                if (!rhs.hi) return true;
                if (refined.hi>=rhs.hi) refined.hi=rhs.hi-1;
            }
        }
        if (refined.hi<refined.lo) return true;
    }
    for (unsigned i=0; i<m->slots; ++i) {
        unsigned src_id=src->out[i];
        NEED(src_id && src_id<=m->slots+m->n);
        NEED(contains(m->block[to].inv[i],src_id==id ? refined : env[src_id]));
    }
    return true;
}

/* SSA use sites and types have already been checked against the typed
   WASM stack. The interval pass alone is not a type checker. */
bool safe(const Mir *m, unsigned bytes) {
    NEED(m->nb && m->nb<=BLOCKS && m->n<=ROWS && m->slots<=SLOTS && m->args<=m->slots);
    for (unsigned i=0; i<m->slots; ++i) {
        Range r=i<m->args ? m->pre[i] : (Range){0,0};
        NEED(r.lo<=r.hi && contains(top(m->type[i]),r));
        NEED(contains(m->block[0].inv[i],r));
    }
    for (unsigned b=0; b<m->nb; ++b) {
        const Basic *block=&m->block[b];
        Range env[IDS]={{0}};
        for (unsigned i=0; i<m->slots; ++i) {
            Range r=block->inv[i];
            NEED(r.lo<=r.hi && contains(top(m->type[i]),r));
            env[i+1]=r;
        }
        NEED(block->first<=m->n && block->count<=m->n-block->first);
        for (unsigned j=block->first; j<block->first+block->count; ++j) {
            Row e=m->row[j];
            NEED(e.a<IDS && e.b<IDS && transfer(e,env,m->slots+1+j,bytes));
        }
        NEED(block->arg<=m->slots+m->n);
        if (block->term==RET) continue;
        NEED(edge(m,block,block->yes,env,true));
        if (block->term==BR_IF) NEED(edge(m,block,block->no,env,false));
    }
    return true;
}
