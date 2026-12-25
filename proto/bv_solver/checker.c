#include "bv.h"

/* No solver calls. Check the expression DAG before considering evidence. */
static int valid(const VC *v, uint64_t m) {
    if (!v->n || v->n > CAP || v->code[v->n-1].op < EQ) return 0;
    for (unsigned i = 0; i < 2; ++i)
        if (v->domain[i].lo > v->domain[i].hi || v->domain[i].hi > m) return 0;
    for (unsigned i = 0; i < v->n; ++i) {
        Expr e = v->code[i];
        if (e.op > ULE || (e.op > LITERAL && e.a >= i) || (e.op >= ADD && e.b >= i)) return 0;
        if (e.op >= SHL && e.op <= ROR && e.imm >= v->w) return 0;
        if ((e.op == DIV && !e.imm) || e.imm > m) return 0;
    }
    return 1;
}

/* Concrete scalar semantics, deliberately different from the solver's
 * bit-sliced ripple adders, multiplier and restoring divider. */
static int eval(const VC *v, uint64_t m, uint64_t x, uint64_t y) {
    uint64_t r[CAP];
    for (unsigned i = 0; i < v->n; ++i) {
        Expr e = v->code[i];
        uint64_t a = e.op > LITERAL ? r[e.a] : 0, b = e.op >= ADD ? r[e.b] : 0;
        uint64_t d = e.imm, z;
        switch (e.op) {
        case X: z=x; break;
        case Y: z=y; break;
        case LITERAL: z=d; break;
        case SHL: z=a<<d; break;
        case SHR: z=a>>d; break;
        case ROL: z=d ? (a<<d | a>>(v->w-d)) : a; break;
        case ROR: z=d ? (a>>d | a<<(v->w-d)) : a; break;
        case DIV: z=a/d; break;
        case ADD: z=a+b; break;
        case SUB: z=a-b; break;
        case MUL: z=a*b; break;
        case AND: z=a&b; break;
        case OR: z=a|b; break;
        case XOR: z=a^b; break;
        case CARRY: z=a>m-b; break;
        case EQ: z=a==b; break;
        case ULT: z=a<b; break;
        case ULE: z=a<=b; break;
        default: return 0;
        }
        r[i]=z&m;
    }
    return r[v->n-1] == 1;
}

/* Check that each claimed enclosure follows from already verified ones.
 * A claim may weaken a fact, never make it stronger. */
static int bounds(const VC *v, uint64_t m, const Fact *f) {
    for (unsigned i = 0; i < v->n; ++i) {
        Expr e = v->code[i];
        Fact a = e.op > LITERAL ? f[e.a] : (Fact){0};
        Fact b = e.op >= ADD ? f[e.b] : (Fact){0};
        uint64_t d=e.imm, lo=0, hi=m, z=0, o=0;
        switch (e.op) {
        case X: case Y: lo=v->domain[e.op].lo; hi=v->domain[e.op].hi; break;
        case LITERAL: lo=hi=d; break;
        case ADD:
            if (a.hi <= m-b.hi || a.lo > m-b.lo) {
                lo=(a.lo+b.lo)&m; hi=(a.hi+b.hi)&m;
            }
            break;
        case SUB:
            if (a.lo >= b.hi || a.hi < b.lo) {
                lo=(a.lo-b.hi)&m; hi=(a.hi-b.lo)&m;
            }
            break;
        case MUL:
            if (!b.hi || a.hi <= m/b.hi) { lo=a.lo*b.lo; hi=a.hi*b.hi; }
            break;
        case DIV: lo=a.lo/d; hi=a.hi/d; break;
        case AND: z=a.zero|b.zero; o=a.one&b.one; hi=a.hi<b.hi?a.hi:b.hi; break;
        case OR: z=a.zero&b.zero; o=a.one|b.one; lo=a.lo>b.lo?a.lo:b.lo; break;
        case XOR: z=(a.one&b.one)|(a.zero&b.zero); o=(a.zero&b.one)|(a.one&b.zero); break;
        case SHR: lo=a.lo>>d; hi=a.hi>>d; z=a.zero>>d; o=a.one>>d; break;
        case SHL: z=(a.zero<<d)|((UINT64_C(1)<<d)-1); o=a.one<<d; break;
        case CARRY: lo=a.lo>m-b.lo; hi=a.hi>m-b.hi; break;
        case EQ: lo=a.lo==a.hi && b.lo==b.hi && a.lo==b.lo; hi=1; break;
        case ULT: lo=a.hi<b.lo; hi=a.lo<b.hi; break;
        case ULE: lo=a.hi<=b.lo; hi=a.lo<=b.hi; break;
        default: break; /* rotate: no interval information */
        }
        Fact q = f[i];
        if (q.lo>q.hi || q.hi>m || (q.one&q.zero) || (q.one|q.zero)>m) return 0;
        if (q.lo > lo && q.lo > (o&m)) return 0;
        if (q.hi < hi && q.hi < (~z&m)) return 0;
        /* Only the common high prefix of an interval is known. */
        uint64_t same=m, diff=q.lo^q.hi;
        while (diff) { same <<= 1; diff >>= 1; }
        if (q.one & ~(o | (same&q.lo))) return 0;
        if (q.zero & ~(z | (same&~q.hi))) return 0;
    }
    return f[v->n-1].lo == 1 && f[v->n-1].hi == 1;
}

/* Match the exact word-algebra theorem, including all side conditions. */
static int rewrite(const VC *v, uint64_t m, unsigned rule) {
    const Expr *t = v->code;
    Expr g=t[v->n-1], l=t[g.a], r=t[g.b];
    if (g.op == ULE) {
        if (rule == REDUCE_SHIFT) return l.op == SHR && l.a == g.b;
        if (rule == MASK_DOWN) return l.op == AND && l.a == g.b;
        if (rule != ALIGN_UP || l.op > Y || r.op != AND || t[r.a].op != ADD) return 0;
        Expr sum=t[r.a], mask=t[r.b], add=t[sum.b];
        return sum.a==g.a && add.op==LITERAL && mask.op==LITERAL &&
            (add.imm & (add.imm+1))==0 && mask.imm==(m^add.imm) &&
            v->domain[l.op].hi <= m-add.imm;
    }
    if (g.op != EQ) return 0;
    Expr a = l.op > LITERAL ? t[l.a] : (Expr){0};
    Expr b = l.op >= ADD ? t[l.b] : (Expr){0};
    switch (rule) {
    case ROT_INVERSE:
        return ((l.op==ROL && a.op==ROR) || (l.op==ROR && a.op==ROL)) &&
            l.imm==a.imm && a.a==g.b;
    case ROT_SPLIT:
        return l.op==OR && a.op==SHL && b.op==SHR && r.op==ROL &&
            a.a==r.a && b.a==r.a && a.imm==r.imm && a.imm+b.imm==v->w;
    case WRAP_CANCEL:
        return ((l.op==SUB && a.op==ADD) || (l.op==ADD && a.op==SUB)) &&
            a.a==g.b && a.b==l.b;
    case MUL_SHIFT:
        return l.op==MUL && b.op==LITERAL && r.op==SHL && l.a==r.a && b.imm==(UINT64_C(1)<<r.imm);
    case DIV_SHIFT:
        return l.op==DIV && r.op==SHR && l.a==r.a && l.imm==(UINT64_C(1)<<r.imm);
    case EXACT_DIV:
        return l.op==DIV && a.op==MUL && a.a==g.b && r.op<=Y && t[a.b].op==LITERAL &&
            t[a.b].imm==l.imm && v->domain[r.op].hi<=m/l.imm;
    case OVERFLOW:
        return l.op==ULT && a.op==ADD && r.op==CARRY && l.b==a.a && a.a==r.a && a.b==r.b;
    case NO_OVERFLOW:
        return l.op==ULE && b.op==ADD && l.a==b.a && r.op==ULE && r.a==l.a &&
            t[r.b].op==SUB && t[r.b].b==b.b && t[t[r.b].a].op==LITERAL && t[t[r.b].a].imm==m;
    default: return 0;
    }
}

/* Check the solver's coverage bitmap by enumerating the original ranges,
 * not by replaying its bit-plane construction. At most 4096 assignments. */
static int blast(const VC *v, uint64_t m, const Cert *p) {
    uint64_t expected[BLOCKS] = {0};
    unsigned width=0, count[2], mask[2];
    for (unsigned i=0; i<2; ++i) {
        unsigned k=p->plan.bits[i];
        if (k>MAX_BITS-width) return 0;
        width+=k;
        mask[i]=(1u<<k)-1;
        Range d=v->domain[i];
        if ((d.lo^d.hi)>mask[i]) return 0;
        count[i]=(unsigned)(d.hi-d.lo)+1;
    }
    for (unsigned i=0; i<count[0]; ++i) for (unsigned j=0; j<count[1]; ++j) {
        uint64_t x=v->domain[0].lo+i, y=v->domain[1].lo+j;
        unsigned lane=(x&mask[0]) | ((y&mask[1])<<p->plan.bits[0]);
        expected[lane/64] |= UINT64_C(1)<<(lane%64);
        if (!eval(v,m,x,y)) return 0;
    }
    for (unsigned i=0; i<BLOCKS; ++i) if (expected[i]!=p->plan.active[i]) return 0;
    return 1;
}

int check(const VC *v, const Cert *p) {
    if (v->w!=32 && v->w!=64) return 0;
    uint64_t m=UINT64_MAX>>(64-v->w);
    if (!valid(v,m)) return 0;
    switch (p->kind) {
    case BOUNDS: return bounds(v,m,p->facts);
    case REWRITE: return rewrite(v,m,p->rule);
    case BLAST: return blast(v,m,p);
    case COUNTEREXAMPLE:
        for (unsigned i=0; i<2; ++i)
            if (p->witness[i]<v->domain[i].lo || p->witness[i]>v->domain[i].hi) return 0;
        return !eval(v,m,p->witness[0],p->witness[1]);
    default: return 0;
    }
}
