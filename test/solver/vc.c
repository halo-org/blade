#include "blade.h"
#include <stdlib.h>
#include <string.h>

/* Public constructors define the trusted input language, not proof rules.
   Words are little-endian tuples of literals, arrays are store chains. */
static void require(bool ok) { if (!ok) abort(); }
static void lit(const VC *v, int p) { require(p && -v->n <= p && p <= v->n); }
static void term(const VC *v, int t) { require(t > 0 && t <= v->nt); }

void init(VC *v) {
    v->n = v->nz = 1;
    v->nt = v->nh = v->nb = 0;
    v->node[1] = (Node){INPUT, 0, 0, 0};
    memset(v->intern, 0, sizeof(v->intern));
}

int input(VC *v) {
    require(v->n < N);
    v->node[++v->n] = (Node){INPUT, 0, 0, 0};
    return v->n;
}

static int node(VC *v, int op, int x, int y, int k) {
    if (op != DIFF && x > y) { int t = x; x = y; y = t; }
    unsigned h = ((unsigned)x * 31 + y) * 31 + k;
    h = ((h * 31 + op) * 2654435761u) >> 22;
    for (int i = v->intern[h]; i; i = v->next[i]) {
        Node p = v->node[i];
        if (p.op == op && p.x == x && p.y == y && p.k == k) return i;
    }
    int i = input(v);
    v->node[i] = (Node){op, x, y, k};
    v->next[i] = v->intern[h];
    return v->intern[h] = i;
}

void assume(VC *v, int p) {
    lit(v, p);
    require(v->nh < H);
    v->hyp[v->nh++] = p;
}

int both(VC *v, int p, int q) {
    lit(v, p); lit(v, q);
    if (p == -q || p == -1 || q == -1) return -1;
    if (p == 1) return q;
    if (q == 1 || p == q) return p;
    return node(v, G_AND, p, q, 0);
}

int either(VC *v, int p, int q) { return -both(v, -p, -q); }

int parity(VC *v, int p, int q) {
    lit(v, p); lit(v, q);
    if (p == q) return -1;
    if (p == -q) return 1;
    if (abs(p) == 1) return p == 1 ? -q : q;
    if (abs(q) == 1) return q == 1 ? -p : p;
    int id = node(v, G_XOR, abs(p), abs(q), 0);
    return (p < 0) == (q < 0) ? id : -id;
}

int integer(VC *v) {
    require(v->nz < Z);
    return v->nz++;
}

int le(VC *v, int x, int y, int k) {
    require(x >= 0 && x < v->nz && y >= 0 && y < v->nz);
    return node(v, DIFF, x, y, k);
}

int fresh(VC *v) {
    require(v->nt < T);
    v->term[++v->nt] = (Term){0};
    return v->nt;
}

int app(VC *v, int symbol, int x, int y) {
    require(symbol > 0);
    term(v, x); term(v, y);
    int t = fresh(v);
    v->term[t] = (Term){symbol, x, y, 0};
    return t;
}

int equal(VC *v, int x, int y) {
    term(v, x); term(v, y);
    return node(v, G_EQ, x, y, 0);
}

Array array(int symbol) {
    require(symbol > 0);
    return (Array){NULL, symbol, 0, 0};
}

Array store(const Array *previous, int index, int value) {
    return (Array){previous, 0, index, value};
}

/* McCarthy read-over-write. Only observed reads need an instance. */
int select_at(VC *v, const Array *a, int index) {
    if (!a->previous) return app(v, a->symbol, index, index);
    term(v, a->value);
    int fallback = select_at(v, a->previous, index);
    int guard = equal(v, a->index, index);
    int t = fresh(v);
    v->term[t] = (Term){0, a->value, fallback, guard};
    return t;
}

Word literal(int width, uint64_t c) {
    require(width > 0 && width <= 64);
    Word a = {.width = width};
    for (int i = 0; i < width; ++i) a.bit[i] = (c >> i) & 1 ? 1 : -1;
    return a;
}

Word bits(VC *v, int width) {
    Word a = literal(width, 0);
    for (int i = 0; i < width; ++i) a.bit[i] = input(v);
    return a;
}

/* Normalize equal operands and masks before building bit gates. */
static bool identical(Word a, Word b) {
    require(a.width == b.width);
    return !memcmp(a.bit, b.bit, a.width * sizeof(int));
}

Word band(VC *v, Word a, Word b) {
    if (identical(a, b)) return a;
    for (int i = 0; i < a.width; ++i) a.bit[i] = both(v, a.bit[i], b.bit[i]);
    return a;
}

Word bor(VC *v, Word a, Word b) {
    if (identical(a, b)) return a;
    for (int i = 0; i < a.width; ++i) a.bit[i] = either(v, a.bit[i], b.bit[i]);
    return a;
}

Word bxor(VC *v, Word a, Word b) {
    if (identical(a, b)) return literal(a.width, 0);
    for (int i = 0; i < a.width; ++i) a.bit[i] = parity(v, a.bit[i], b.bit[i]);
    return a;
}

Word shift(Word a, int left) {
    Word b = literal(a.width, 0);
    if (left > -a.width && left < a.width)
        for (int i = 0; i < a.width; ++i)
            if (i+left >= 0 && i+left < a.width) b.bit[i+left] = a.bit[i];
    return b;
}

Word add(VC *v, Word a, Word b) {
    if (identical(a, b)) return shift(a, 1);
    Word zero = literal(a.width, 0);
    if (identical(a, zero)) return b;
    if (identical(b, zero)) return a;
    int carry = -1;
    for (int i = 0; i < a.width; ++i) {
        int x = a.bit[i], y = b.bit[i], p = parity(v, x, y);
        a.bit[i] = parity(v, p, carry);
        if (i+1 != a.width) {
            int g = both(v, x, y);
            carry = either(v, g, both(v, p, carry));
        }
    }
    return a;
}

int same(VC *v, Word a, Word b) {
    if (identical(a, b)) return 1;
    int p = 1;
    for (int i = 0; i < a.width; ++i)
        p = both(v, p, -parity(v, a.bit[i], b.bit[i]));
    return p;
}

int ule(VC *v, Word a, Word b) {
    if (identical(a, b)) return 1;
    int p = 1;
    for (int i = 0; i < a.width; ++i) {
        int x = a.bit[i], y = b.bit[i];
        int lt = both(v, -x, y);
        int eq = -parity(v, x, y);
        p = either(v, lt, both(v, eq, p));
    }
    return p;
}

/* Propagate the common unsigned interval prefix as units. Blast only
   residual bounds on the suffix. Empty and singleton intervals are exact. */
void range(VC *v, Word a, uint64_t lo, uint64_t hi) {
    if (lo > hi || lo > (UINT64_MAX >> (64-a.width))) {
        assume(v, -1);
        return;
    }
    uint64_t mask = UINT64_MAX >> (64-a.width);
    if (hi > mask) hi = mask;
    while (a.width && (((lo ^ hi) >> (a.width-1)) & 1) == 0) {
        int i = --a.width;
        assume(v, (lo >> i) & 1 ? a.bit[i] : -a.bit[i]);
        mask >>= 1;
    }
    if (a.width && (lo & mask)) assume(v, ule(v, literal(a.width, lo), a));
    if (a.width && (hi & mask) != mask) assume(v, ule(v, a, literal(a.width, hi)));
}

bool well_formed(const BV *v) {
    if (v->w!=32 && v->w!=64) return false;
    uint64_t m=UINT64_MAX>>(64-v->w);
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

int predicate(VC *v, BV formula, Word x, Word y) {
    require(v->nb < MAX_BV && well_formed(&formula));
    require(x.width == (int)formula.w && y.width == x.width);
    for (int j = 0; j < x.width; ++j) { lit(v,x.bit[j]); lit(v,y.bit[j]); }
    int id = input(v);
    v->node[id] = (Node){PRED, v->nb, 0, 0};
    v->bv[v->nb++] = (Predicate){formula, {x,y}};
    return id;
}
