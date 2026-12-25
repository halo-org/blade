/* Independent certificate kernel. No solver state or solver algorithms.
   Only the original VC is trusted. Every trace and model field is hostile. */
#include "blade.h"
#include <stdlib.h>
#include <setjmp.h>
#include <string.h>

/* Concrete scalar semantics, deliberately different from the solver's
 * bit-sliced ripple adders, multiplier and restoring divider. */
static int eval(const BV *v, uint64_t m, uint64_t x, uint64_t y) {
    uint64_t r[CAP];
    for (unsigned i = 0; i < v->n; ++i) {
        Expr e = v->code[i];
        uint64_t a = e.op > LITERAL ? r[e.a] : 0, b = e.op >= ADD ? r[e.b] : 0;
        uint64_t d = e.imm, z;
        switch (e.op) {
        case X: case Y: z=e.op==X ? x : y; break;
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
static int bounds(const BV *v, uint64_t m, const Fact *f) {
    for (unsigned i = 0; i < v->n; ++i) {
        Expr e = v->code[i];
        Fact a = e.op > LITERAL ? f[e.a] : (Fact){0};
        Fact b = e.op >= ADD ? f[e.b] : (Fact){0};
        uint64_t d=e.imm, lo=0, hi=m, z=0, o=0;
        switch (e.op) {
        case X: case Y: lo=v->domain[e.op].lo; hi=v->domain[e.op].hi; break;
        case LITERAL: lo=hi=d; break;
        case ADD:
            if (a.hi<=m-b.hi || a.lo>m-b.lo) { lo=(a.lo+b.lo)&m; hi=(a.hi+b.hi)&m; }
            break;
        case SUB:
            if (a.lo>=b.hi || a.hi<b.lo) { lo=(a.lo-b.hi)&m; hi=(a.hi-b.lo)&m; }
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
static int rewrite(const BV *v, uint64_t m, unsigned rule) {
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

/* BLAST is a bounded finite-domain rule, not a sample of the domain.
   Count by offsets so an endpoint of UINT64_MAX cannot wrap the loop. */
static bool theorem(const BV *v, const Cert *p) {
    uint64_t m=UINT64_MAX>>(64-v->w);
    if (p->kind==BOUNDS) return bounds(v,m,p->facts);
    if (p->kind==REWRITE) return rewrite(v,m,p->rule);
    Range x=v->domain[0], y=v->domain[1];
    uint64_t a=x.hi-x.lo, b=y.hi-y.lo, cap=1u<<MAX_BITS;
    if (p->kind!=BLAST || a>=cap || b>=cap/(a+1)) return false;
    for (unsigned i=0; i<=a; ++i) for (unsigned j=0; j<=b; ++j)
        if (!eval(v,m,x.lo+i,y.lo+j)) return false;
    return true;
}

/* Definitional CNF, in a stable order for resolution references. */
void axioms(const VC *v, void (*put)(int, const int *)) {
    put(1, (int[]){1});
    for (int i = 2; i <= v->n; ++i) {
        Node g = v->node[i];
        int x = g.x, y = g.y;
        if (g.op == G_AND) {
            put(2, (int[]){-i, x}); put(2, (int[]){-i, y});
            put(3, (int[]){i, -x, -y});
        } else if (g.op == G_XOR) {
            put(3, (int[]){-i, x, y}); put(3, (int[]){-i, -x, -y});
            put(3, (int[]){i, -x, y}); put(3, (int[]){i, x, -y});
        }
    }
    for (int i = 0; i < v->nh; ++i) put(1, &v->hyp[i]);
}

static jmp_buf invalid;
static void need(bool b) { if (!b) longjmp(invalid, 1); }
static int truth(const int *b, int p) { return p < 0 ? !b[-p] : b[p]; }

static bool holds(const Predicate *p, const int *b) {
    uint64_t x[2]={0};
    for (int a=0; a<2; ++a) {
        Range r=p->formula.domain[a];
        for (int j=0; j<p->arg[a].width; ++j)
            x[a] |= (uint64_t)truth(b,p->arg[a].bit[j]) << j;
        if (x[a]<r.lo || x[a]>r.hi) return true;
    }
    return eval(&p->formula,UINT64_MAX>>(64-p->formula.w),x[0],x[1]);
}

/* Re-evaluate the original circuit, not its CNF. The finite graph of each
   uninterpreted function extends to a total function by defaulting to 0. */
static void model(const VC *v, const Model *m) {
    const int *u = m->value;
    int b[N+1] = {0, 1};
    need(m->z[0] == 0);
    for (int i = 1; i < v->nz; ++i)
        need(m->z[i] >= -(INT64_C(1)<<50) && m->z[i] <= (INT64_C(1)<<50));
    for (int i = 2; i <= v->n; ++i) {
        Node g = v->node[i];
        int x = g.x, y = g.y;
        switch (g.op) {
        case INPUT: need((unsigned)m->bit[i] <= 1); b[i] = m->bit[i]; break;
        case G_AND: b[i] = truth(b,x) && truth(b,y); break;
        case G_XOR: b[i] = truth(b,x) != truth(b,y); break;
        case DIFF: b[i] = m->z[x] - m->z[y] <= g.k; break;
        case PRED: b[i] = holds(&v->bv[x], b); break;
        case G_EQ: b[i] = u[x] == u[y]; break;
        default: need(false);
        }
    }
    for (int i = 1; i <= v->nt; ++i) {
        Term a = v->term[i];
        if (a.guard) need(u[i] == u[truth(b,a.guard) ? a.x : a.y]);
        if (a.f) for (int j = 1; j < i; ++j) {
            Term c = v->term[j];
            if (c.f == a.f && u[c.x] == u[a.x] && u[c.y] == u[a.y]) need(u[i] == u[j]);
        }
    }
    for (int i = 0; i < v->nh; ++i) need(truth(b,v->hyp[i]));
}

static int db[L], start[C+1], used, count, cursor;
static const Result *proof;
static int token(void) {
    need(cursor < proof->len);
    int p = proof->trace[cursor++];
    need(p >= -C && p <= C); /* includes all IDs; safe to negate */
    return p;
}
static int index_of(int max) {
    int i = token();
    need(i > 0 && i <= max);
    return i;
}
static void append(int n, const int *a) {
    need(count < C && used + n < L);
    start[++count] = used;
    for (int j = 0; j < n; ++j) db[used++] = a[j];
    db[used++] = 0;
}

/* Set of disjuncts: reject tautologies, suppress duplicates. */
static int clause[N+1];
static void include(int p) { need(clause[abs(p)] != -p); clause[abs(p)] = p; }
static void resolution(const VC *v) {
    for (int j = start[index_of(count)]; db[j]; ++j) include(db[j]);
    int p;
    while ((p = token())) {
        need(abs(p) <= v->n && clause[abs(p)] == -p);
        bool found = false;
        for (int j = start[index_of(count)]; db[j]; ++j) {
            if (db[j] == p) found = true;
            else include(db[j]);
        }
        need(found);
        clause[abs(p)] = 0;
    }
}

/* Farkas multipliers are all 1. Negation over integers swaps endpoints
   and changes k to -1-k. At most P signed 32-bit bounds fit in int64_t. */
static void farkas(const VC *v) {
    int coeff[Z] = {0}, p;
    int64_t k = 0;
    while ((p = token())) {
        need(abs(p) <= v->n);
        Node a = v->node[abs(p)];
        need(a.op == DIFF);
        coeff[a.x] += p > 0 ? 1 : -1;
        coeff[a.y] -= p > 0 ? 1 : -1;
        k += p > 0 ? (int64_t)a.k : -1LL-a.k;
        include(-p);
    }
    for (int i = 0; i < v->nz; ++i) need(!coeff[i]);
    need(k < 0);
}

/* Replay only justified merges. No congruence search in the checker. */
static void equality(const VC *v) {
    int u[T+1], op, d = index_of(v->n);
    Node goal = v->node[d];
    need(goal.op == G_EQ);
    include(d);
    for (int i = 1; i <= v->nt; ++i) u[i] = i;
    while ((op = token())) {
        int x, y;
        if (op == UNION) {
            int p = index_of(v->n);
            Node a = v->node[p];
            need(a.op == G_EQ);
            include(-p);
            x = a.x; y = a.y;
        } else if (op == READ) {
            x = index_of(v->nt);
            Term a = v->term[x];
            int b = token();
            need(a.guard && abs(b) == 1);
            include(-b * a.guard);
            y = b > 0 ? a.x : a.y;
        } else {
            need(op == CONG);
            x = index_of(v->nt); y = index_of(v->nt);
            Term a = v->term[x], b = v->term[y];
            need(a.f && a.f == b.f && u[a.x] == u[b.x] && u[a.y] == u[b.y]);
        }
        int old = u[x];
        for (int i = 1; i <= v->nt; ++i) if (u[i] == old) u[i] = u[y];
    }
    need(u[goal.x] == u[goal.y]);
}

bool check(const VC *v, const Result *r) {
    if (setjmp(invalid)) return false;
    if (r->verdict == SAT) { model(v, &r->model); return true; }
    need(r->verdict == UNSAT && r->len > 0 && r->len <= P);
    proof = r; count = used = cursor = 0;
    axioms(v, append);
    while (cursor < r->len) {
        memset(clause, 0, (v->n+1) * sizeof(int));
        switch (token()) {
        case WORD: {
            int id=index_of(v->n), x=v->node[id].x;
            need(v->node[id].op==PRED && theorem(&v->bv[x].formula,&r->lemmas[x]));
            include(id);
            break;
        }
        case RES: resolution(v); break;
        case FARKAS: farkas(v); break;
        case EUF: equality(v); break;
        default: need(false);
        }
        int a[N], n = 0;
        for (int i = 1; i <= v->n; ++i) if (clause[i]) a[n++] = clause[i];
        if (!n) return cursor == r->len;
        append(n, a);
    }
    return false;
}
