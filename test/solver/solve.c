#include "blade.h"
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>



static uint64_t min(uint64_t x, uint64_t y) { return x<y?x:y; }
static uint64_t max(uint64_t x, uint64_t y) { return x>y?x:y; }
static unsigned bit_count(uint64_t x) {
    unsigned n=0;
    while (x) { x>>=1; ++n; }
    return n;
}

/* Reduced product: refine an interval by forced bits, then infer the
 * interval's common prefix. Mixed wrapping/non-wrapping sums widen. */
static int infer(const BV *v, Fact *facts, uint64_t m) {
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

static int algebra(const BV *v, uint64_t m) {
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

static uint64_t circuit(const BV *v, uint64_t xy[2][64]) {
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
static void blast(const BV *v, Cert *p) {
    unsigned width=0, dim[2];
    for (unsigned i=0; i<2; ++i) {
        Range d=v->domain[i];
        dim[i]=bit_count(d.lo^d.hi);
        width+=dim[i];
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
            unsigned n=dim[i], shift=i ? dim[0] : 0;
            uint64_t mask=(1u<<n)-1;
            for (unsigned j=0; j<v->w; ++j)
                xy[i][j]=j<n ? plane(base,j+shift) : splat(d.lo>>j);
            if (d.hi-d.lo==mask) continue;
            for (unsigned k=0; k<64; ++k) {
                uint64_t x=(d.lo&~mask)|(((base+k)>>shift)&mask);
                if (x<d.lo || x>d.hi) active&=~(UINT64_C(1)<<k);
            }
        }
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

static void prove_word(const BV *v, Cert *p) {
    *p=(Cert){0};
    uint64_t m=UINT64_MAX>>(64-v->w);
    if (infer(v,p->facts,m)) { p->kind=BOUNDS; return; }
    int rule=algebra(v,m);
    if (rule>=0) { p->kind=REWRITE; p->rule=(unsigned)rule; return; }
    *p=(Cert){0};
    blast(v,p);
}

/* Untrusted, fixed-size solver. The checker never sees this state. */
typedef struct { int n, *p; } Clause;
static struct {
    const VC *v;
    Result *r;
    Stats stats;
    int nc, used, level, size, head;
    int watch[2*N+1], value[N+1], depth[N+1], reason[N+1], trail[N];
    bool seen[N+1], phase[N+1];
    double score[N+1], bump;
    int ndiff, neq, diff[N], eq[N];
} s;
static Clause db[C+1];
static int pool[L], next[2*C+2];
static jmp_buf exhausted;

static void emit(int x) {
    if (s.r->len == P) longjmp(exhausted, 1);
    s.r->trace[s.r->len++] = x;
}

/* Watch keys 2*id and 2*id+1 track slots 0 and 1. */
static void attach(int p, int w) {
    next[w] = s.watch[N+p];
    s.watch[N+p] = w;
}

static void put(int n, const int *p) {
    if (s.nc == C || s.used + n >= L) longjmp(exhausted, 1);
    int id = ++s.nc;
    db[id] = (Clause){n, pool+s.used};
    memcpy(db[id].p, p, n * sizeof(int));
    s.used += n+1; /* same capacity accounting as checker */
    if (n >= 2) {
        attach(p[0], 2*id);
        attach(p[1], 2*id+1);
    }
}

static int value(int p) { return p < 0 ? -s.value[-p] : s.value[p]; }
static int level(int p) { return s.depth[abs(p)]; }

static bool assign(int p, int cause) {
    if (value(p)) return value(p) > 0;
    int x = abs(p);
    s.value[x] = p > 0 ? 1 : -1;
    s.reason[x] = cause;
    s.depth[x] = s.level;
    s.trail[s.size++] = p;
    return true;
}

static int propagate(void) {
    while (s.head < s.size) {
        int *link = &s.watch[N-s.trail[s.head++]];
        while (*link) {
            int w = *link, slot = w & 1;
            Clause c = db[w/2];
            int other = c.p[1-slot];
            if (value(other) <= 0) {
                int j = 2;
                while (j < c.n && value(c.p[j]) < 0) ++j;
                if (j < c.n) {
                    *link = next[w];
                    int p = c.p[j];
                    c.p[j] = c.p[slot];
                    c.p[slot] = p;
                    attach(p, w);
                    continue;
                }
                if (!assign(other, w/2)) return w/2;
            }
            link = &next[w];
        }
    }
    return 0;
}

static void undo(int to) {
    while (s.size && level(s.trail[s.size-1]) > to)
        s.value[abs(s.trail[--s.size])] = 0;
    if (s.head > s.size) s.head = s.size;
    s.level = to;
}

static void highest(int *p, int n) {
    for (int i = 1; i < n; ++i) if (level(p[i]) > level(p[0])) {
        int tmp = p[0]; p[0] = p[i]; p[i] = tmp;
    }
}

/* Resolve backwards to the first UIP; at level zero resolve all the
   way to the empty clause. The proof needs no learned-clause literals. */
static bool learn(int id) {
    int a[N], n = 1, open = 0, cursor = s.size, pivot = 0;
    ++s.stats.conflicts;
    emit(RES); emit(id);
    for (;;) {
        Clause c = db[id];
        for (int i = 0; i < c.n; ++i) {
            int p = c.p[i], x = abs(p);
            if (p == pivot || s.seen[x]) continue;
            s.seen[x] = true;
            s.score[x] += s.bump;
            if (level(p) == s.level) ++open;
            else a[n++] = p;
        }
        if (!open) break;
        do { pivot = s.trail[--cursor]; } while (!s.seen[abs(pivot)]);
        s.seen[abs(pivot)] = false;
        if (!--open && s.level) break;
        id = s.reason[abs(pivot)];
        emit(pivot); emit(id);
    }
    emit(0);
    if (!s.level) return false;
    a[0] = -pivot;
    for (int i = 1; i < n; ++i) s.seen[abs(a[i])] = false;
    highest(a+1, n-1);
    undo(n > 1 ? level(a[1]) : 0);
    put(n, a);
    assign(a[0], s.nc);
    s.bump *= 1.05;
    if (s.bump > 1e80) {
        s.bump *= 1e-80;
        for (int i = 1; i <= s.v->n; ++i) s.score[i] *= 1e-80;
    }
    return true;
}

/* Theories return true premises of a contradiction. Watch the latest
   two levels so the clause remains active across nonchronological jumps. */
static int lemma(int *premises, int n) {
    int k = 0;
    for (int i = 0; i < n; ++i) {
        int p = premises[i];
        if (!s.seen[abs(p)]) {
            s.seen[abs(p)] = true;
            premises[k++] = -p;
        }
    }
    for (int i = 0; i < k; ++i) s.seen[abs(premises[i])] = false;
    highest(premises, k);
    highest(premises+1, k-1);
    undo(level(premises[0]));
    put(k, premises);
    return s.nc;
}

/* Difference constraints are edges y -> x of weight k. A negative cycle
   supplies a Farkas certificate; otherwise potentials give an integer model. */
static int arithmetic(void) {
    const VC *v = s.v;
    int64_t *z = s.r->model.z;
    int parent[Z], why[Z], last = 0;
    memset(z, 0, v->nz * sizeof(*z));
    for (int round = 0; round < v->nz; ++round) {
        last = -1;
        for (int j = 0; j < s.ndiff; ++j) {
            int p = s.diff[j], b = value(p);
            if (!b) continue;
            Node a = v->node[p];
            int x = b > 0 ? a.x : a.y, y = b > 0 ? a.y : a.x;
            int64_t candidate = z[y] + (b > 0 ? a.k : -1LL-a.k);
            if (z[x] > candidate) {
                z[x] = candidate;
                parent[x] = y;
                why[x] = p*b;
                last = x;
            }
        }
        if (last < 0) {
            int64_t zero = z[0];
            for (int i = 0; i < v->nz; ++i) z[i] -= zero;
            return 0;
        }
    }
    for (int j = 0; j < v->nz; ++j) last = parent[last];
    int p[Z], n = 0, x = last;
    emit(FARKAS);
    do {
        emit(p[n++] = why[x]);
        x = parent[x];
    } while (x != last);
    emit(0);
    ++s.stats.cycles;
    return lemma(p, n);
}

/* Proof forest: each parent link remembers a merge and the earlier
   links justifying it. Slice the log to explain a single disequality. */
typedef struct { uint64_t set[(T+63)/64]; } Deps;
typedef struct { Deps deps; int op, x, y; } Merge;
static Merge merges[T];
static int parent[T+1], why[T+1], nm;

static int root(int t, Deps *deps) {
    while (parent[t] != t) {
        if (deps) for (int j = 0; j < (T+63)/64; ++j)
            deps->set[j] |= merges[why[t]].deps.set[j];
        t = parent[t];
    }
    return t;
}

static bool merge(int a, int b, int op, int x, int y) {
    Deps deps = {{0}};
    int i = root(a, &deps), j = root(b, &deps);
    if (i == j) return false;
    if (op == CONG) {
        Term l = s.v->term[a], r = s.v->term[b];
        root(l.x, &deps); root(l.y, &deps);
        root(r.x, &deps); root(r.y, &deps);
    }
    deps.set[nm/64] |= UINT64_C(1) << (nm%64);
    parent[i] = j;
    why[i] = nm;
    merges[nm++] = (Merge){deps, op, x, y};
    return true;
}

static int explanation(int d) {
    int p[T], n = 0;
    Deps deps = {{0}};
    Node goal = s.v->node[d];
    root(goal.x, &deps); root(goal.y, &deps);
    p[n++] = -d;
    emit(EUF); emit(d);
    for (int i = 0; i < nm; ++i) if (deps.set[i/64] >> (i%64) & 1) {
        Merge m = merges[i];
        emit(m.op); emit(m.x);
        if (m.op != UNION) emit(m.y);
        if (m.op == UNION) p[n++] = m.x;
        if (m.op == READ) p[n++] = s.v->term[m.x].guard * m.y;
    }
    emit(0);
    ++s.stats.explanations;
    return lemma(p, n);
}

static int equality(void) {
    const VC *v = s.v;
    nm = 0;
    for (int i = 1; i <= v->nt; ++i) parent[i] = i;
    for (int i = 0; i < s.neq; ++i) {
        int p = s.eq[i];
        Node a = v->node[p];
        if (value(p) > 0) merge(a.x, a.y, UNION, p, 0);
    }
    for (int i = 1; i <= v->nt; ++i) {
        Term t = v->term[i];
        if (t.guard && value(t.guard)) {
            int b = value(t.guard);
            merge(i, b > 0 ? t.x : t.y, READ, i, b);
        }
    }
    bool changed;
    do {
        changed = false;
        for (int i = 1; i <= v->nt; ++i) {
            Term a = v->term[i];
            if (!a.f) continue;
            for (int j = 1; j < i; ++j) {
                Term b = v->term[j];
                if (a.f == b.f && root(a.x,NULL) == root(b.x,NULL) &&
                    root(a.y,NULL) == root(b.y,NULL))
                    changed |= merge(i, j, CONG, i, j);
            }
        }
    } while (changed);
    for (int i = 1; i <= v->nt; ++i) s.r->model.value[i] = root(i, NULL);
    for (int i = 0; i < s.neq; ++i) {
        int p = s.eq[i];
        Node a = v->node[p];
        if (value(p) < 0 && root(a.x,NULL) == root(a.y,NULL)) return explanation(p);
    }
    return 0;
}

static int decide(void) {
    int best = 0;
    for (int i = 2; i <= s.v->n; ++i)
        if (!s.value[i] && (!best || s.score[i] > s.score[best])) best = i;
    return best;
}

static int search(void) {
    int conflict = 0, budget = 64, left = budget;
    for (int i = 1; i <= s.nc; ++i) {
        if (db[i].n == 1 && !assign(db[i].p[0], i)) { conflict = i; break; }
    }
    for (;;) {
        if (!conflict) conflict = propagate();
        if (!conflict && s.ndiff) conflict = arithmetic();
        if (!conflict && s.v->nt) conflict = equality();
        if (conflict) {
            if (!learn(conflict)) return UNSAT;
            conflict = 0;
            if (!--left) {
                undo(0);
                ++s.stats.restarts;
                budget += budget/2;
                left = budget;
            }
        } else {
            int p = decide();
            if (!p) {
                for (int i = 1; i <= s.v->n; ++i) s.r->model.bit[i] = value(i) > 0;
                return SAT;
            }
            ++s.level;
            ++s.stats.decisions;
            assign(s.phase[p] ? p : -p, 0);
        }
    }
}

/* Universal BV facts enter the same resolution database as theory lemmas.
   A failing word assignment is only a branching hint, never a clause. */
static void word(int id, int ix) {
    const Predicate *atom = &s.v->bv[ix];
    Cert *cert = &s.r->lemmas[ix];
    prove_word(&atom->formula, cert);
    if (cert->kind == COUNTEREXAMPLE) {
        for (int a = 0; a < 2; ++a) {
            for (int k = 0; k < atom->arg[a].width; ++k) {
                int p = atom->arg[a].bit[k];
                s.phase[abs(p)] = ((cert->witness[a] >> k) & 1) != (p < 0);
            }
        }
    } else if (cert->kind != NO_LEMMA) {
        emit(WORD); emit(id);
        put(1, &id);
    }
}

Stats solve(const VC *v, Result *out) {
    s.stats = (Stats){0};
    s.nc = s.used = s.level = s.head = s.size = s.ndiff = s.neq = 0;
    memset(s.watch + N-v->n, 0, (2*v->n+1)*sizeof(int));
    memset(s.value, 0, (v->n+1)*sizeof(int));
    memset(s.phase, 0, (v->n+1)*sizeof(bool));
    memset(s.seen, 0, (v->n+1)*sizeof(bool));
    memset(s.score, 0, (v->n+1)*sizeof(double));
    s.v = v; s.r = out; s.bump = 1;
    out->verdict = UNKNOWN;
    out->len = 0;
    memset(out->model.z, 0, v->nz * sizeof(int64_t));
    if (setjmp(exhausted)) return s.stats;
    axioms(v, put);
    for (int i = 2; i <= v->n; ++i) {
        if (v->node[i].op == PRED) word(i, v->node[i].x);
        if (v->node[i].op == DIFF) s.diff[s.ndiff++] = i;
        if (v->node[i].op == G_EQ) s.eq[s.neq++] = i;
    }
    out->verdict = search();
    if (!check(v,out)) out->verdict = UNKNOWN;
    return s.stats;
}
