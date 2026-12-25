#include "nf.h"

static int add(uint64_t *x, uint64_t y) {
    if (UINT64_MAX-*x < y) return 0;
    *x+=y;
    return 1;
}

static Cost maxima(Cost a, Cost b) {
    if (a.stack<b.stack) a.stack=b.stack;
    if (a.work<b.work) a.work=b.work;
    if (a.heap<b.heap) a.heap=b.heap;
    return a;
}

Error fits(Cost actual, Cost limit) {
    if (actual.stack>limit.stack) return STACK_LIMIT;
    if (actual.work>limit.work) return WORK_LIMIT;
    if (actual.heap>limit.heap) return HEAP_LIMIT;
    return OK;
}

/* One work unit per instruction plus explicit WORK charges. Heap counts
   cumulative requests. Stack includes a return slot for every invocation
   and the saved frame pointer for machine frames. MIR public choices are
   nondeterministic. For raw code require identical path costs at joins:
   a cost on an infeasible branch must never be reported as exact. */
static Error bounds(const Function *fn, unsigned id, unsigned rank, int machine, Scratch *m) {
    for (unsigned pc=fn->n; pc--;) {
        if (!m->reachable[pc]) continue;
        Inst a=fn->code[pc];
        Cost r={0};
        if (a.op!=RETURN) {
            unsigned next=(a.op==JUMP || (a.op==GUARD && rank<a.d)) ? a.imm : pc+1;
            r=m->tail[next];
        }
        if (a.op==BRANCH) {
            Cost other=m->tail[a.imm];
            if (machine && (r.stack!=other.stack || r.work!=other.work || r.heap!=other.heap))
                return INEXACT;
            r=maxima(r,other);
        }
        if (a.op==CALL) {
            Cost child=m->table[rank-a.d][a.imm].cost;
            if (child.stack>r.stack) r.stack=child.stack;
            if (!add(&r.work,child.work) || !add(&r.heap,child.heap)) return OVERFLOW;
        }
        if (!add(&r.work,1) || (a.op==WORK && !add(&r.work,a.imm)) ||
            (a.op==ALLOC && !add(&r.heap,a.imm))) return OVERFLOW;
        m->tail[pc]=r;
    }
    Cost *result=&m->table[rank][id].cost;
    *result=m->tail[0];
    return add(&result->stack, (uint64_t)fn->locals+(machine ? 16 : 8)) ? OK : OVERFLOW;
}

Error analyze(const Program *p, int machine, Scratch *mem, Report *report) {
    if (!mem || !report) return BAD_MIR;
    uint8_t order[FN];
    Error e=termination(p,order);
    if (e) return e;
    *report=(Report){0};
    for (unsigned r=0; r<=p->rank; ++r) {
        for (unsigned i=0; i<p->n; ++i) {
            unsigned f=order[i];
            report->failed=f;
            e=taint(&p->fn[f],f,r,mem);
            if (!e) e=bounds(&p->fn[f],f,r,machine,mem);
            if (e) return e;
            report->max[f]=maxima(report->max[f],mem->table[r][f].cost);
        }
    }
    report->failed=p->n;
    return OK;
}
