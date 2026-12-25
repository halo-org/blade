#include "bv.h"

static uint64_t min(uint64_t x, uint64_t y) { return x<y?x:y; }
static uint64_t max(uint64_t x, uint64_t y) { return x>y?x:y; }
static unsigned bits(uint64_t x) {
    unsigned n=0;
    while (x) { x>>=1; ++n; }
    return n;
}

/* Reduced product: refine an interval by forced bits, then infer the
 * interval's common prefix. Mixed wrapping/non-wrapping sums widen. */
static int infer(const VC *v, Fact *facts, uint64_t m) {
    for (unsigned i=0; i<v->n; ++i) {
        Expr e=v->code[i];
        uint64_t c=e.imm;
        Fact x=e.op>LITERAL?facts[e.a]:(Fact){0};
        Fact y=e.op>=ADD?facts[e.b]:(Fact){0};
        Fact z={0,m,0,0};
        switch (e.op) {
        case X: case Y: z.lo=v->domain[e.op].lo; z.hi=v->domain[e.op].hi; break;
        case LITERAL: z.lo=z.hi=c; break;
        case ADD: case SUB:
            if (e.op==SUB) {
                if ((x.lo<y.hi)==(x.hi<y.lo)) { z.lo=(x.lo-y.hi)&m; z.hi=(x.hi-y.lo)&m; }
            } else if ((x.lo>m-y.lo)==(x.hi>m-y.hi)) {
                z.lo=(x.lo+y.lo)&m; z.hi=(x.hi+y.hi)&m;
            }
            break;
        case MUL:
            if (x.hi && m/x.hi<y.hi) break;
            z.lo=x.lo*y.lo; z.hi=x.hi*y.hi; break;
        case DIV: z.lo=x.lo/c; z.hi=x.hi/c; break;
        case SHR:
            z.lo=x.lo>>c; z.hi=x.hi>>c;
            z.zero=x.zero>>c; z.one=x.one>>c; break;
        case SHL: z.zero=~(~x.zero<<c); z.one=x.one<<c; break;
        case AND: z.hi=min(x.hi,y.hi); z.zero=x.zero|y.zero; z.one=x.one&y.one; break;
        case OR: z.lo=max(x.lo,y.lo); z.zero=x.zero&y.zero; z.one=x.one|y.one; break;
        case XOR: {
            uint64_t known=(x.zero|x.one)&(y.zero|y.one);
            z.one=known&(x.one^y.one); z.zero=known&~z.one;
            break;
        }
        case CARRY: z.lo=x.lo>m-y.lo; z.hi=x.hi>m-y.hi; break;
        case EQ: z.hi=1; z.lo=min(x.lo,y.lo)==max(x.hi,y.hi); break;
        case ULT: z.lo=y.lo>x.hi; z.hi=y.hi>x.lo; break;
        case ULE: z.lo=y.lo>=x.hi; z.hi=y.hi>=x.lo; break;
        default: break;
        }
        z.one &= m; z.zero &= m;
        z.lo=max(z.lo,z.one); z.hi=min(z.hi,m^z.zero);
        uint64_t varying=z.lo^z.hi;
        for (unsigned j=1; j<v->w; j*=2) varying|=varying>>j;
        z.one |= z.lo&~varying;
        z.zero |= (m^z.lo)&~varying;
        facts[i]=z;
    }
    return facts[v->n-1].lo==1;
}

static int algebra(const VC *v, uint64_t m) {
    const Expr *e=v->code;
    Expr g=e[v->n-1], l=e[g.a], r=e[g.b];
    if (g.op==ULE) {
        if (l.op==SHR && g.b==l.a) return REDUCE_SHIFT;
        if (l.op==AND && g.b==l.a) return MASK_DOWN;
        if (r.op==AND && l.op<=Y && e[r.b].op==LITERAL && e[r.a].op==ADD) {
            Expr a=e[r.a], k=e[a.b];
            if (k.op==LITERAL && a.a==g.a && e[r.b].imm+k.imm==m &&
                !(k.imm&(k.imm+1)) && v->domain[l.op].hi<=e[r.b].imm) return ALIGN_UP;
        }
    }
    if (g.op!=EQ || l.op<=LITERAL) return -1;
    Expr a=e[l.a];
    if ((l.op==ROR || l.op==ROL) && a.op==(l.op==ROR?ROL:ROR) &&
        a.imm==l.imm && a.a==g.b) return ROT_INVERSE;
    if (l.op==DIV) {
        if (r.op==SHR && l.a==r.a && l.imm==(UINT64_C(1)<<r.imm)) return DIV_SHIFT;
        if (a.op==MUL && a.a==g.b && r.op<=Y && e[a.b].op==LITERAL &&
            e[a.b].imm==l.imm && m/l.imm>=v->domain[r.op].hi) return EXACT_DIV;
    }
    if (l.op<ADD) return -1;
    Expr b=e[l.b];
    if ((l.op==SUB || l.op==ADD) && a.op==(l.op==ADD?SUB:ADD) &&
        a.a==g.b && l.b==a.b) return WRAP_CANCEL;
    if (l.op==MUL && r.op==SHL && b.op==LITERAL && l.a==r.a &&
        b.imm==(UINT64_C(1)<<r.imm)) return MUL_SHIFT;
    if (l.op==OR && r.op==ROL && a.op==SHL && b.op==SHR &&
        r.a==a.a && a.a==b.a && a.imm==r.imm && b.imm==v->w-r.imm) return ROT_SPLIT;
    if (l.op==ULT && r.op==CARRY && a.op==ADD &&
        a.a==l.b && r.a==l.b && a.b==r.b) return OVERFLOW;
    if (l.op==ULE && r.op==ULE && b.op==ADD && e[r.b].op==SUB) {
        Expr sub=e[r.b], k=e[sub.a];
        if (l.a==r.a && l.a==b.a && sub.b==b.b && k.op==LITERAL && k.imm==m) return NO_OVERFLOW;
    }
    return -1;
}

/* Bit planes: each uint64_t represents the same bit in 64 assignments. */
static uint64_t splat(unsigned bit) { return -(uint64_t)(bit&1); }
static uint64_t subtract(unsigned w, const uint64_t *a, const uint64_t *b, uint64_t *r) {
    uint64_t borrow=0;
    for (unsigned j=0; j<w; ++j) {
        r[j]=a[j]^b[j]^borrow;
        borrow=(~a[j]&b[j]) | (~(a[j]^b[j])&borrow);
    }
    return borrow;
}

static void divide(unsigned w, const uint64_t *a, uint64_t d, uint64_t *r) {
    uint64_t rem[64]={0}, divisor[64], diff[64];
    for (unsigned j=0; j<w; ++j) divisor[j]=splat(d>>j);
    for (unsigned i=w; i--;) {
        uint64_t top=rem[w-1];
        for (unsigned j=w-1; j; --j) rem[j]=rem[j-1];
        rem[0]=a[i];
        r[i]=top|~subtract(w,rem,divisor,diff);
        for (unsigned j=0; j<w; ++j) rem[j]^=(rem[j]^diff[j])&r[i];
    }
}

static uint64_t circuit(const VC *v, uint64_t xy[2][64]) {
    uint64_t t[CAP][64];
    unsigned w=v->w;
    for (unsigned i=0; i<v->n; ++i) {
        Expr e=v->code[i];
        const uint64_t *a=t[e.op>LITERAL ? e.a : 0], *b=t[e.op>=ADD ? e.b : 0];
        uint64_t *r=t[i], tmp[64];
        uint64_t c=0, d=e.imm;
        if (e.op==MUL || e.op>=CARRY)
            for (unsigned j=0; j<w; ++j) r[j]=0;
        switch (e.op) {
        case X: case Y:
            for (unsigned j=0; j<w; ++j) r[j]=xy[e.op][j];
            break;
        case SUB: subtract(w,a,b,r); break;
        case DIV: divide(w,a,d,r); break;
        case ULT: r[0]=subtract(w,a,b,tmp); break;
        case ULE: r[0]=~subtract(w,b,a,tmp); break;
        case EQ:
            for (unsigned j=0; j<w; ++j) c|=a[j]^b[j];
            r[0]=~c; break;
        case ADD: case CARRY:
            for (unsigned j=0; j<w; ++j) {
                if (e.op==ADD) r[j]=a[j]^b[j]^c;
                c=(a[j]&b[j])|(c&(a[j]^b[j]));
            }
            if (e.op==CARRY) r[0]=c;
            break;
        case MUL:
            for (unsigned p=0; p<w; ++p) if (a[p]) {
                c=0;
                for (unsigned j=p; j<w; ++j) {
                    uint64_t x=r[j], y=a[p]&b[j-p];
                    r[j]=x^y^c; c=(x&y)|(c&(x^y));
                }
            }
            break;
        default:
            for (unsigned j=0; j<w; ++j) switch (e.op) {
            case LITERAL: r[j]=splat(d>>j); break;
            case SHL: r[j]=j>=d?a[j-d]:0; break;
            case SHR: r[j]=j+d<w?a[j+d]:0; break;
            case ROL: r[j]=a[(j+w-d)%w]; break;
            case ROR: r[j]=a[(j+d)%w]; break;
            case AND: r[j]=a[j]&b[j]; break;
            case OR: r[j]=a[j]|b[j]; break;
            case XOR: r[j]=a[j]^b[j]; break;
            }
        }
    }
    return t[v->n-1][0];
}

static uint64_t probe(Range d, unsigned i) {
    uint64_t mid=d.lo+(d.hi-d.lo)/2;
    switch (i) {
    case 0: return d.lo;
    case 1: return d.hi;
    case 2: return mid;
    case 3: return d.lo+(d.lo<d.hi);
    case 4: return d.hi-(d.lo<d.hi);
    case 5: return mid+(mid<d.hi);
    case 6: return d.lo+(d.hi-d.lo)/4;
    default: return d.hi-(d.hi-d.lo)/4;
    }
}

/* The low six bits of lane number have fixed truth tables. Higher
 * bits are constant across the block. Avoid transposing 64 words per VC. */
static uint64_t plane(unsigned base, unsigned bit) {
    static const uint64_t low[6]={
        UINT64_C(0xaaaaaaaaaaaaaaaa), UINT64_C(0xcccccccccccccccc),
        UINT64_C(0xf0f0f0f0f0f0f0f0), UINT64_C(0xff00ff00ff00ff00),
        UINT64_C(0xffff0000ffff0000), UINT64_C(0xffffffff00000000)
    };
    return bit<6 ? low[bit] : splat(base>>bit);
}

/* Use every low-bit assignment when possible. Larger domains get 8x8
 * deterministic boundary probes for witnesses only, never for validity. */
static void blast(const VC *v, Cert *p) {
    unsigned width=0;
    for (unsigned i=0; i<2; ++i) {
        Range d=v->domain[i];
        p->plan.bits[i]=bits(d.lo^d.hi);
        width+=p->plan.bits[i];
    }
    int exact=width<=MAX_BITS;
    unsigned lanes=exact ? 1u<<width : 64;
    for (unsigned base=0; base<lanes; base+=64) {
        uint64_t xy[2][64];
        uint64_t active=lanes<64 ? (UINT64_C(1)<<lanes)-1 : UINT64_MAX;
        for (unsigned i=0; i<2; ++i) {
            Range d=v->domain[i];
            if (!exact) {
                for (unsigned j=0; j<v->w; ++j) xy[i][j]=0;
                for (unsigned k=0; k<8; ++k) {
                    uint64_t x=probe(d,k);
                    uint64_t pattern=i ? UINT64_C(255)<<(8*k) : UINT64_C(0x0101010101010101)<<k;
                    for (unsigned j=0; j<v->w; ++j) xy[i][j]|=splat(x>>j)&pattern;
                }
                continue;
            }
            unsigned n=p->plan.bits[i], shift=i ? p->plan.bits[0] : 0;
            uint64_t mask=(1u<<n)-1;
            for (unsigned j=0; j<v->w; ++j)
                xy[i][j]=j<n ? plane(base,j+shift) : splat(d.lo>>j);
            if (d.hi-d.lo==mask) continue;
            for (unsigned k=0; k<64; ++k) {
                uint64_t x=(d.lo&~mask)|(((base+k)>>shift)&mask);
                if (x<d.lo || x>d.hi) active&=~(UINT64_C(1)<<k);
            }
        }
        p->plan.active[base/64]=active;
        uint64_t bad=active&~circuit(v,xy);
        if (bad) {
            uint64_t lane=bad&-bad;
            p->kind=COUNTEREXAMPLE;
            for (unsigned i=0; i<2; ++i) {
                uint64_t x=0;
                for (unsigned j=0; j<v->w; ++j) if (xy[i][j]&lane) x|=UINT64_C(1)<<j;
                p->witness[i]=x;
            }
            return;
        }
    }
    if (exact) p->kind=BLAST;
}

void solve(const VC *v, Cert *p) {
    *p=(Cert){0};
    uint64_t m=UINT64_MAX>>(64-v->w);
    if (infer(v,p->facts,m)) { p->kind=BOUNDS; return; }
    int rule=algebra(v,m);
    if (rule>=0) { p->kind=REWRITE; p->rule=(unsigned)rule; return; }
    *p=(Cert){.kind=UNKNOWN,.plan={{0},{0}}};
    blast(v,p);
}
