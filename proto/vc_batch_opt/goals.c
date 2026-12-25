#include "goals.h"
#include <stddef.h>
#include "blade.h"

/* No PRED opcodes: lower word arithmetic into the bit gates understood
 * by the independent proof kernel, not solver-only word lemmas. */
static _Thread_local VC vc;

static void build(Request q) {
    VC *v = &vc;
    init(v);
    int w = q.width, k = q.arg, bad = !!(q.family & WEAKEN);
    uint64_t max = UINT64_MAX >> (64-w);
    switch (q.family & ~WEAKEN) {
    case SLICE: {
        /* A w-byte lookahead behind k bytes of mandatory padding. */
        int start = integer(v), i = integer(v), stop = integer(v), end = integer(v);
        assume(v, le(v, 0, start, 0));
        assume(v, le(v, start, i, 0));
        assume(v, le(v, i, stop, -w+bad));
        assume(v, le(v, stop, end, -k));
        assume(v, -le(v, i, end, -w-k));
        break;
    }
    case INCREMENT: {
        /* Advancing the arena cursor by k cannot wrap. */
        Word x = bits(v,w);
        range(v, x, 0, max-k+bad);
        /* Ripple just the observable carry, not w dead sum bits. */
        int carry = -1;
        for (int i = 0; i < w; ++i) {
            int bit = x.bit[i];
            carry = ((uint64_t)k >> i) & 1 ? either(v, bit, carry) : both(v, bit, carry);
        }
        assume(v, carry);
        break;
    }
    case SHIFT: {
        /* Packing a field into the top w-k bits loses no input bits. */
        Word x = bits(v,w);
        range(v, x, 0, max >> (k-bad));
        assume(v, -same(v, x, shift(shift(x, k), -k)));
        break;
    }
    case ALIGN: {
        /* An aligned base + byte offset k has offset k and stays in
         * the same page. Only the low 12 bits can generate a carry
         * across the page boundary; compare them before/after addition. */
        Word x = bits(v,w);
        Word masked = band(v, x, literal(w,4095-bad));
        assume(v, same(v, masked, literal(w,0)));
        x.width = 12;
        Word offset = literal(12,k), p = add(v, x, offset);
        int same_page = ule(v,x,p), byte = same(v,p,offset);
        assume(v, -both(v,same_page,byte));
        break;
    }
    case COPY: {
        /* Forward copy preserves the value at k despite later stores. */
        Array src = array(1), dst[11];
        int index[10];
        dst[0] = array(2);
        for (int i = 0; i < w; ++i) {
            index[i] = fresh(v);
            if (i > k) assume(v, -equal(v,index[k],index[i]));
            int val = bad && i == k ? fresh(v) : select_at(v,&src,index[i]);
            dst[i+1] = store(&dst[i],index[i],val);
        }
        int before = select_at(v,&src,index[k]);
        int after = select_at(v,&dst[w],index[k]);
        assume(v, -equal(v, before, after));
        break;
    }
    }
}

Rows statement(Request q) {
    _Static_assert(INPUT == 0 && G_AND == 1 && G_XOR == 2 && DIFF == 3 && G_EQ == 4,
                   "solver gate numbering");
    _Static_assert(sizeof(Node) == 16 && sizeof(Term) == 16, "four i32 per row");
    build(q);
    return (Rows){vc.n,vc.nt,vc.nh,vc.nz,vc.node+1,vc.term+1,vc.hyp};
}

#ifdef PROVER
_Static_assert(N==768 && H==64 && T==48 && C==2304 && L==16384 && P==65536,
               "generated solver header must match the kernel limits");
static _Thread_local Result result;

bool has_counterexample(Request q) {
    build(q);
    solve(&vc, &result);
    return result.verdict == SAT && check(&vc, &result);
}

const int *prove(Request q, unsigned *length) {
    build(q);
    solve(&vc, &result);
    if (result.verdict != UNSAT || result.len <= 0 || result.len > 65536) return NULL;
    *length = result.len;
    return result.trace;
}
#endif
