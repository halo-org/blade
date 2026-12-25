#include "kernel.h"

/* Trusted statements. All free variables are universally quantified:
   x,y,z over naturals; A,B,C over arbitrary finite lists of naturals.
   SUB saturates at zero. EQ64 compares low 64 bits. */
const char *const names[] = {
    "add_zero", "add_assoc", "mul_distrib", "append_index",
    "swap_length", "swap_multiset", "midpoint_safe", "midpoint_progress",
    "align_16", "mask_partition", "loop_invariant", "slice_bounds"
};
const size_t theorem_count = sizeof names / sizeof *names;

#define eq(a,b) mk(EQ,a,b)
#define le(a,b) mk(LE,a,b)
#define imp(a,b) mk(IMP,a,b)
#define both(a,b) mk(BOTH,a,b)
#define add(a,b) mk(ADD,a,b)
#define sub(a,b) mk(SUB,a,b)
#define mul(a,b) mk(MUL,a,b)
#define succ(a) mk(SUCC,a,0)
#define cat(a,b) mk(CAT,a,b)
#define cons(a,b) mk(CONS,a,b)
#define len(a) mk(LEN,a,0)
#define count(a,k) mk(COUNT,a,k)
#define mask(a,m) mk(BAND,a,number(m))

Id statement(size_t i) {
    Id x = mk(X,0,0), y = mk(Y,0,0), z = mk(Z,0,0);
    Id a = mk(A,0,0), b = mk(B,0,0), c = mk(C,0,0);
    switch (i) {
    case 0: return eq(add(x,number(0)),x);
    case 1: return eq(add(add(x,y),z),add(x,add(y,z)));
    case 2: return eq(mul(add(x,y),z),add(mul(x,z),mul(y,z)));
    case 3: return imp(le(succ(x),len(b)),le(succ(add(len(a),x)),len(cat(a,b))));
    case 4: case 5: {
        /* Any prefix, interstitial list, suffix and pair of elements. */
        Id before = cat(a,cons(x,cat(b,cons(y,c))));
        Id after  = cat(a,cons(y,cat(b,cons(x,c))));
        return i == 4 ? eq(len(before),len(after)) : eq(count(before,z),count(after,z));
    }
    case 6: case 7: {
        Id mid = add(x,mk(HALF,sub(y,x),0));
        if (i == 7) return imp(le(succ(x),y),le(succ(mid),y));
        return imp(le(x,y),imp(le(y,number(UINT32_MAX)),
                   both(le(x,mid),both(le(mid,y),le(mid,number(UINT32_MAX))))));
    }
    case 8: return eq(mask(mask(x,UINT64_MAX - 15),15),number(0));
    case 9: return mk(EQ64,mk(BOR,mask(x,UINT64_MAX - 15),mask(x,15)),x);
    case 10: return imp(eq(add(x,y),z),imp(le(number(1),y),
                    both(eq(add(succ(x),sub(y,number(1))),z),le(succ(x),z))));
    case 11: return imp(le(x,y),imp(le(y,len(a)),
                    imp(le(succ(z),sub(y,x)),le(succ(add(x,z)),len(a)))));
    default: return 0;
    }
}
