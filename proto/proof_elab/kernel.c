#include "kernel.h"
#include <string.h>

typedef struct { Id goal, ih, hyp[8]; unsigned n; } Sequent;
Term terms[TERMS];
static Sequent stack[16];
static unsigned used, depth, pending;
static int overflow;
static System system_;
static Poly sum;

static Id intern(Term t) {
    for (Id i = 1; i < used; ++i) {
        Term r = terms[i];
        if (r.kind == t.kind && r.a == t.a && r.b == t.b && r.value == t.value) return i;
    }
    if (used == TERMS) { overflow = 1; return 0; }
    terms[used] = t;
    return (Id)used++;
}

Id mk(enum Kind k, Id a, Id b) { return intern((Term){k,a,b,0}); }
Id number(uint64_t n) { return intern((Term){NUM,0,0,n}); }
static Sequent *top(void) { return &stack[depth - 1]; }
Id target(void) { return depth ? top()->goal : 0; }

int start(size_t n) {
    used = depth = 1;
    overflow = pending = 0;
    *top() = (Sequent){.goal = statement(n)};
    return target() && !overflow;
}

static Id subst(Id i, Id value) {
    Term t = terms[i];
    if (t.kind == X) return value;
    if (!t.a) return i;
    return mk(t.kind,subst(t.a,value),subst(t.b,value));
}

/* One definitional equation or a single use of the current induction
   hypothesis. No rule for swaps, array accesses or midpoint bounds. */
Id reduct(Id i) {
    Term t = terms[i], l = terms[t.a], r = terms[t.b], h = terms[top()->ih];
    if (h.kind == EQ && i == h.a) return h.b;
    switch (t.kind) {
    case ADD:
        if (l.kind == NUM && l.value == 0) return t.b;
        if (l.kind == SUCC) return mk(SUCC,mk(ADD,l.a,t.b),0);
        break;
    case MUL:
        if (l.kind == NUM && l.value == 0) return t.a;
        if (l.kind == SUCC) return mk(ADD,t.b,mk(MUL,l.a,t.b));
        break;
    case LEN: case COUNT:
        if (l.kind == CAT)
            return mk(ADD,mk(t.kind,l.a,t.b),mk(t.kind,l.b,t.b));
        if (l.kind == CONS) {
            Id inc = t.kind == LEN ? number(1) : mk(HIT,l.a,t.b);
            return mk(ADD,inc,mk(t.kind,l.b,t.b));
        }
        break;
    case BAND:
        if (r.kind == NUM && r.value == 0) return number(0);
        if (l.kind == BAND && r.kind == NUM && terms[l.b].kind == NUM)
            return mk(BAND,l.a,number(terms[l.b].value & r.value));
        break;
    default: break;
    }
    return 0;
}

static Id rewrite(Id i, int *at) {
    if (!i) return 0;
    if ((*at)-- == 0) return reduct(i);
    Term t = terms[i];
    Id a = rewrite(t.a,at);
    if (a) return mk(t.kind,a,t.b);
    if (*at < 0) return 0; /* position already visited but not reducible */
    Id b = rewrite(t.b,at);
    return b ? mk(t.kind,t.a,b) : 0;
}

/* EQ64 over constants, X, AND and OR is pointwise. Two evaluations cover
   both possible input bits independently at every bit position. */
static int bits(Id i, uint64_t x, uint64_t *out) {
    Term t = terms[i];
    if (t.kind == X) { *out = x; return 1; }
    if (t.kind == NUM) { *out = t.value; return 1; }
    if (t.kind != BAND && t.kind != BOR) return 0;
    uint64_t a, b;
    if (!bits(t.a,x,&a) || !bits(t.b,x,&b)) return 0;
    *out = t.kind == BAND ? a & b : a | b;
    return 1;
}

/* Affine certificates. Each fact means polynomial >= 0. Nonlinear
   subterms are opaque nonnegative atoms, not samples or free rewrites. */
static int exact_sub(Id a, Id b) {
    for (unsigned i = 0; i < top()->n; i++) {
        Term p = terms[top()->hyp[i]], l = terms[p.a];
        if (p.kind == LE && p.b == a && (p.a == b || (l.kind == SUCC && l.a == b)))
            return 1;
    }
    return 0;
}

static Poly *fact(System *s) {
    if (s->n == FACTS) return NULL;
    Poly *p = &s->fact[s->n++];
    memset(p,0,sizeof *p);
    return p;
}

static int expand(System *s, Poly *p, Id i, int sign) {
    /* At most 4096 uint32 leaves per system and 16 summands per close:
       even after doubling and subtraction the int64 operations fit. */
    if (++s->visited > 4096) return 0;
    Term t = terms[i];
    switch (t.kind) {
    case ADD: return expand(s,p,t.a,sign) && expand(s,p,t.b,sign);
    case SUB:
        if (exact_sub(t.a,t.b)) return expand(s,p,t.a,sign) && expand(s,p,t.b,-sign);
        break;
    case SUCC: p->c[0] += sign; return expand(s,p,t.a,sign);
    case NUM:
        if (t.value <= UINT32_MAX) { p->c[0] += sign * (int64_t)t.value; return 1; }
        break;
    case HALF: {
        Poly *bound = fact(s); /* 2 floor(t/2) <= t */
        if (!bound || !expand(s,bound,t.a,1)) return 0;
        bound->c[i] -= 2;
        break;
    }
    default: break;
    }
    p->c[i] += sign;
    return 1;
}

int constraints(System *s) {
    if (!target() || terms[target()].kind != LE) return 0;
    s->visited = s->n = 0;
    memset(&s->goal,0,sizeof s->goal);
    for (unsigned j = 0; j <= top()->n; ++j) {
        int last = j == top()->n;
        Term t = terms[last ? target() : top()->hyp[j]];
        if (t.kind != EQ && t.kind != LE) return 0;
        Poly *p = last ? &s->goal : fact(s);
        if (!p || !expand(s,p,t.b,1) || !expand(s,p,t.a,-1)) return 0;
        if (t.kind == EQ) {
            Poly *neg = fact(s);
            if (!neg) return 0;
            for (unsigned k = 0; k < used; ++k) neg->c[k] = -p->c[k];
        }
    }
    return 1;
}

int sufficient(const Poly *goal, const Poly *acc, int scale) {
    /* Integer rounding: scale*g >= acc - (scale-1) implies g >= 0. */
    for (unsigned i = 0; i < used; ++i)
        if (scale * goal->c[i] - acc->c[i] < (i ? 0 : 1 - scale)) return 0;
    return 1;
}

static int linear(unsigned op) {
    if (!pending) {
        if (!constraints(&system_)) return 0;
        memset(&sum,0,sizeof sum);
    }
    if (op == CLOSE || op == CLOSE_DOUBLE) {
        if (!sufficient(&system_.goal,&sum,op == CLOSE ? 1 : 2)) return 0;
        pending = 0;
        --depth;
        return 1;
    }
    if (op < USE || op - USE >= system_.n || pending == 16) return 0;
    for (unsigned i = 0; i < used; ++i) sum.c[i] += system_.fact[op - USE].c[i];
    ++pending;
    return 1;
}

int step(uint8_t op) {
    if (!target() || overflow) return 0;
    Sequent *s = top();
    Term t = terms[s->goal];
    if (op == CLOSE || op == CLOSE_DOUBLE || (op >= USE && op < REDUCE))
        return linear(op);
    if (pending) return 0;
    if (op >= REDUCE) {
        int at = op - REDUCE;
        s->goal = rewrite(s->goal,&at);
        return s->goal && !overflow;
    }
    if (op == INTRO && t.kind == IMP && s->n < 8) {
        s->hyp[s->n++] = t.a;
        s->goal = t.b;
        return 1;
    }
    if (op == REFL && t.kind == EQ && t.a == t.b) { --depth; return 1; }
    if (op == BIT_CASES && t.kind == EQ64) {
        for (int i = 0; i < 2; i++) {
            uint64_t a, b, x = i ? UINT64_MAX : 0;
            if (!bits(t.a,x,&a) || !bits(t.b,x,&b) || a != b) return 0;
        }
        --depth;
        return 1;
    }
    if (depth == 16) return 0;
    Sequent left = *s;
    if (op == SPLIT && t.kind == BOTH) {
        left.goal = t.a;
        s->goal = t.b;
    } else if (op == ANTISYM && t.kind == EQ) {
        left.goal = mk(LE,t.a,t.b);
        s->goal = mk(LE,t.b,t.a);
    } else if (op == INDUCT_X && t.kind == EQ && !s->ih && !s->n) {
        left.goal = subst(s->goal,number(0));
        s->ih = s->goal;
        s->goal = subst(s->goal,mk(SUCC,mk(X,0,0),0));
    } else return 0;
    stack[depth++] = left;
    return !overflow;
}

int verify(const uint8_t *proof, size_t n) {
    if (n > MAX_PROOF) return 0;
    size_t pc = 0;
    for (size_t i = 0; i < theorem_count; i++) {
        if (!start(i)) return 0;
        while (target()) if (pc == n || !step(proof[pc++])) return 0;
    }
    return pc == n;
}
