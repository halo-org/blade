#include "k1.h"
#include <string.h>

/* Predicative universes, intensional equality and two-constructor inductives.
 * Store full beta/iota normal forms; equality of IDs is conversion. ID 0 is
 * never a term. Space, recursion and work exhaustion all fail closed. */
static Id fail(K1 *k) { k->failed = 1; return 0; }
static unsigned max(unsigned a, unsigned b) { return a > b ? a : b; }

static Id intern(K1 *k, Node t) {
    if (k->failed || !k->fuel) return fail(k);
    --k->fuel;
    uint64_t h = (uint64_t)t.a | (uint64_t)t.b << 16 |
                 (uint64_t)t.c << 32 | (uint64_t)t.d << 48;
    h = (h ^ t.arg ^ ((uint64_t)t.op << 8)) * UINT64_C(0x9e3779b97f4a7c15);
    unsigned i = (unsigned)(h >> 51);
    for (;; ++i) {
        i &= 2 * K1_NODES - 1;
        Id id = k->index[i];
        if (!id) break;
        Node s = k->nodes[id];
        if (s.op == t.op && s.arg == t.arg && s.a == t.a && s.b == t.b &&
            s.c == t.c && s.d == t.d) return id;
    }
    if (k->count + 1 == K1_NODES) return fail(k);
    Node *n = k->nodes;
    unsigned b = n[t.b].free_vars;
    if (b && (t.op == LAM || t.op == PI)) --b;
    t.free_vars = t.op == VAR ? (unsigned)t.arg + 1 :
        max(max(n[t.a].free_vars, b), max(n[t.c].free_vars, n[t.d].free_vars));
    n[++k->count] = t;
    return k->index[i] = (Id)k->count;
}

static Id atom(K1 *k, unsigned op, uint64_t arg) {
    return intern(k, (Node){.op=op, .arg=arg});
}
static Id pair(K1 *k, unsigned op, Id a, Id b) {
    return intern(k, (Node){.op=op, .a=a, .b=b});
}
static Id eq(K1 *k, Id type, Id x, Id y) {
    return intern(k, (Node){.op=EQ, .a=type, .b=x, .c=y});
}

static Id norm(K1 *, Node, unsigned);

/* Replace variable 'cut' with v, shifting free indices past the cut by d.
 * v=0,d>=0 weakens a context; v=0,d=-1 removes an UNUSED binder. */
static Id walk_open(K1 *, Id, unsigned, Id, int, unsigned);
static Id walk(K1 *k, Id x, unsigned cut, Id v, int d, unsigned depth) {
    if (k->nodes[x].free_vars <= cut || (!d && !v)) return x;
    return walk_open(k, x, cut, v, d, depth);
}
static Id walk_open(K1 *k, Id x, unsigned cut, Id v, int d, unsigned depth) {
    Node t = k->nodes[x];
    if (!depth || !k->fuel || k->failed) return fail(k);
    --k->fuel;
    if (t.op == VAR) {
        if (t.arg == cut && v) return walk(k, v, 0, 0, (int)cut, depth-1);
        if (t.arg == cut && d < 0) return fail(k);
        return atom(k, VAR, (unsigned)t.arg + d);
    }
    t.a = walk(k, t.a, cut, v, d, depth-1);
    t.b = walk(k, t.b, cut + (t.op == PI || t.op == LAM), v, d, depth-1);
    t.c = walk(k, t.c, cut, v, d, depth-1);
    t.d = walk(k, t.d, cut, v, d, depth-1);
    return norm(k, t, depth-1);
}
static Id shift(K1 *k, Id x, int d) { return walk(k, x, 0, 0, d, K1_DEPTH); }
static Id apply(K1 *k, Id f, Id x, unsigned depth) {
    return norm(k, (Node){.op=APP, .a=f, .b=x}, depth);
}
static Id norm(K1 *k, Node t, unsigned depth) {
    if (!depth || k->failed) return fail(k);
    Node a = k->nodes[t.a], n = k->nodes[t.d];
    if (t.op == APP && a.op == LAM)
        return walk(k, a.b, 0, t.b, -1, depth-1);
    if (t.op == SUBST && k->nodes[t.b].op == REFL) return t.c;
    if (t.op == REC) {
        if (n.op == ZERO) return t.b;
        if (n.op == SUCC || n.op == CONS) {
            t.d = n.a;
            Id ih = norm(k, t, depth-1);
            Id f = apply(k, t.c, n.a, depth-1);
            Id r = apply(k, f, ih, depth-1);
            return n.op == SUCC ? r : apply(k, r, n.b, depth-1);
        }
    }
    return intern(k, t);
}

/* Bit-blast as a finite-state machine. Process low bits first. Every
 * input variable contributes one independent bit per round. Track exactly
 * the reachable tuples of carries, borrows and delayed bits, not samples.
 * Only terminal flags may have BIT type, observed after round 64. */
enum { REGS = 32, STATES = 256, INPUTS = 16 };
typedef struct {
    struct { Id id; unsigned a, b, mask; } reg[REGS];
    unsigned n, states, inputs, has_literal;
} Circuit;

static unsigned compile(K1 *k, Circuit *c, Id id, unsigned depth) {
    if (!id) return 0;
    for (unsigned i = 1; i <= c->n; ++i) if (c->reg[i].id == id) return i;
    if (!depth || k->failed) return fail(k);
    Node t = k->nodes[id];
    unsigned mask = 0;
    switch (t.op) {
    case VAR: mask = c->inputs; c->inputs *= 2; break;
    case ADD: case CARRY: case ULT: case SHL1:
        mask = c->states; c->states *= 2; break;
    case LIT: c->has_literal = 1; break;
    case XOR: case MSB: break;
    default: return fail(k);
    }
    if (c->inputs > INPUTS || c->states > STATES) return fail(k);
    unsigned a = compile(k, c, t.a, depth-1);
    unsigned b = compile(k, c, t.b, depth-1);
    if (k->failed || c->n + 1 == REGS) return fail(k);
    unsigned r = ++c->n;
    c->reg[r].id = id;
    c->reg[r].a = a;
    c->reg[r].b = b;
    c->reg[r].mask = mask;
    return r;
}

static int decide(K1 *k, Id x, Id y, int flag) {
    Circuit c = {.states=1, .inputs=1};
    unsigned l = compile(k, &c, x, REGS), r = compile(k, &c, y, REGS);
    if (k->failed) return 0;
    uint8_t active[2][STATES] = {{1}};
    unsigned v[REGS] = {0};
    for (unsigned bit = 0; bit < 64; ++bit) {
        int mismatch = 0;
        uint8_t *next = active[1 - bit%2];
        memset(next, 0, c.states);
        for (unsigned s = 0; s < c.states; ++s) if (active[bit%2][s]) {
            for (unsigned in = 0; in < c.inputs; ++in) {
                if (k->fuel < c.n) return 0;
                k->fuel -= c.n;
                unsigned out = 0;
                for (unsigned i = 1; i <= c.n; ++i) {
                    Node t = k->nodes[c.reg[i].id];
                    unsigned a = v[c.reg[i].a], b = v[c.reg[i].b];
                    unsigned mask = c.reg[i].mask, prev = !!(s & mask);
                    switch (t.op) {
                    case VAR:  v[i] = !!(in & mask); break;
                    case LIT:  v[i] = (t.arg >> bit) & 1; break;
                    case XOR:  v[i] = a ^ b; break;
                    case MSB:  v[i] = a; break;
                    case SHL1: v[i] = prev; out |= a * mask; break;
                    case ULT:  v[i] = a < b + prev; out |= v[i] * mask; break;
                    case ADD: case CARRY: {
                        unsigned sum = a + b + prev;
                        out |= (sum >> 1) * mask;
                        v[i] = t.op == ADD ? sum & 1 : sum >> 1;
                        break;
                    }
                    default: return 0;
                    }
                }
                mismatch |= v[l] != v[r];
                next[out] = 1;
            }
        }
        if (mismatch && (!flag || bit == 63)) return 0;
        /* Without literals, transitions are bit-position independent.
         * At a fixed point all later rounds (including bit 63) agree. */
        if (!c.has_literal && !memcmp(active[bit%2], next, c.states)) return !mismatch;
    }
    return 1;
}

/* IND binds X:Type0 in the step signature. Accept only
 *   Pi _:X. X                 (Nat)
 *   Pi _:A. Pi _:X. X         (List A)
 * where X is not free in A. Both have the additional nullary ctor ZERO.
 * Store just the optional field type in the inductive normal form. */
static Id inductive(K1 *k, Id sig) {
    Node s = k->nodes[sig];
    if (s.op != PI) return fail(k);
    Id field = 0;
    unsigned ix = 0;
    if (k->nodes[s.b].op == PI) {
        field = shift(k, s.a, -1);
        s = k->nodes[s.b];
        ix = 1;
    }
    if (s.a != atom(k, VAR, ix) || s.b != atom(k, VAR, ix+1)) return fail(k);
    return pair(k, IND, field, 0);
}

/* Pi n:T. Pi ih:P(n). [Pi head:A.] P(step n [head]) */
static Id step_type(K1 *k, Id t, Id p) {
    Id field = k->nodes[t].a;
    Id ih = apply(k, shift(k, p, 1), atom(k, VAR, 0), K1_DEPTH);
    int d = field ? 3 : 2;
    Id n = atom(k, VAR, d-1);
    Id next = field ? pair(k, CONS, n, atom(k, VAR, 0)) : pair(k, SUCC, n, 0);
    Id ty = apply(k, shift(k, p, d), next, K1_DEPTH);
    if (field) ty = pair(k, PI, shift(k, field, 2), ty);
    return pair(k, PI, t, pair(k, PI, ih, ty));
}

static unsigned byte(K1 *k) {
    return k->pos < k->size ? k->input[k->pos++] : fail(k);
}
static int predicate(K1 *k, Id type, Id domain) {
    Node p = k->nodes[type];
    return p.op == PI && p.a == domain && k->nodes[p.b].op == TYPE;
}

static Judgment read_term(K1 *k, unsigned ctx, unsigned depth) {
    Node *n = k->nodes;
    if (!depth || k->failed) goto reject;
    ++k->terms;
    unsigned op = byte(k);
    Id t, ty;
    Judgment a, b, c, d;
#define READ() read_term(k, ctx, depth-1)
    switch (op) {
    case TYPE: {
        unsigned i = byte(k);
        t = atom(k, TYPE, i);
        ty = atom(k, TYPE, i+1);
        break;
    }
    case VAR: {
        unsigned i = byte(k);
        if (i >= ctx) goto reject;
        t = atom(k, VAR, i);
        ty = shift(k, k->context[ctx-1-i], i+1);
        break;
    }
    case DEF: {
        unsigned i = byte(k);
        if (i >= k->ndefs) goto reject;
        return k->defs[i];
    }
    case PI: case LAM:
        a = READ();
        if (n[a.type].op != TYPE) goto reject;
        k->context[ctx] = a.term;
        b = read_term(k, ctx+1, depth-1);
        t = pair(k, op, a.term, b.term);
        if (op == LAM) ty = pair(k, PI, a.term, b.type);
        else {
            if (n[b.type].op != TYPE) goto reject;
            ty = atom(k, TYPE, max(n[a.type].arg, n[b.type].arg));
        }
        break;
    case APP:
        a = READ(); b = READ();
        if (n[a.type].op != PI || n[a.type].a != b.type) goto reject;
        t = apply(k, a.term, b.term, K1_DEPTH);
        ty = walk(k, n[a.type].b, 0, b.term, -1, K1_DEPTH);
        break;
    case EQ:
        a = READ(); b = READ(); c = READ();
        if (n[a.type].op != TYPE || b.type != a.term || c.type != a.term) goto reject;
        t = eq(k, a.term, b.term, c.term);
        ty = a.type;
        break;
    case REFL:
        a = READ();
        t = pair(k, REFL, a.term, 0);
        ty = eq(k, a.type, a.term, a.term);
        break;
    case SUBST: {
        a = READ(); b = READ(); c = READ();
        Node e = n[b.type];
        if (e.op != EQ || !predicate(k, a.type, e.a) ||
            c.type != apply(k, a.term, e.b, K1_DEPTH)) goto reject;
        t = norm(k, (Node){.op=SUBST, .a=a.term, .b=b.term, .c=c.term}, K1_DEPTH);
        ty = apply(k, a.term, e.c, K1_DEPTH);
        break;
    }
    case IND:
        ty = k->context[ctx] = atom(k, TYPE, 0);
        a = read_term(k, ctx+1, depth-1);
        if (a.type != ty) goto reject;
        t = inductive(k, a.term);
        break;
    case ZERO:
        a = READ();
        if (n[a.term].op != IND) goto reject;
        t = pair(k, ZERO, a.term, 0);
        ty = a.term;
        break;
    case SUCC: case CONS:
        a = READ();
        ty = a.type;
        if (n[ty].op != IND) goto reject;
        if (op == SUCC) {
            if (n[ty].a) goto reject;
            t = pair(k, SUCC, a.term, 0);
        } else {
            b = READ();
            if (n[ty].a != b.type) goto reject;
            t = pair(k, CONS, a.term, b.term);
        }
        break;
    case REC:
        a = READ(); b = READ(); c = READ(); d = READ();
        if (n[d.type].op != IND || !predicate(k, a.type, d.type) ||
            b.type != apply(k, a.term, pair(k, ZERO, d.type, 0), K1_DEPTH) ||
            c.type != step_type(k, d.type, a.term)) goto reject;
        t = norm(k, (Node){.op=REC, .a=a.term, .b=b.term, .c=c.term, .d=d.term}, K1_DEPTH);
        ty = apply(k, a.term, d.term, K1_DEPTH);
        break;
    case WORD: case BIT:
        t = atom(k, op, 0);
        ty = atom(k, TYPE, 0);
        break;
    case LIT: {
        uint64_t val = 0;
        for (unsigned i = 0; i < 64; i += 8) val |= (uint64_t)byte(k) << i;
        t = atom(k, LIT, val);
        ty = atom(k, WORD, 0);
        break;
    }
    case ADD: case XOR: case CARRY: case ULT: case SHL1: case MSB:
        a = READ();
        if (n[a.type].op != WORD) goto reject;
        if (op == SHL1 || op == MSB) t = pair(k, op, a.term, 0);
        else {
            b = READ();
            if (b.type != a.type) goto reject;
            t = pair(k, op, a.term, b.term);
        }
        ty = op == MSB || op == CARRY || op == ULT ? atom(k, BIT, 0) : a.type;
        break;
    case DECIDE:
        a = READ(); b = READ();
        if (a.type != b.type || (n[a.type].op != WORD && n[a.type].op != BIT) ||
            !decide(k, a.term, b.term, n[a.type].op == BIT)) goto reject;
        t = pair(k, DECIDE, a.term, b.term);
        ty = eq(k, a.type, a.term, b.term);
        break;
    default: goto reject;
    }
#undef READ
    if (!k->failed) return (Judgment){t, ty};
reject:
    fail(k);
    return (Judgment){0};
}

int k1_check(K1 *k, const uint8_t *wire, size_t size) {
    k->nodes[0] = (Node){0};
    memset(k->index, 0, sizeof k->index);
    k->input = wire;
    k->size = size;
    k->pos = k->count = k->terms = k->failed = k->ndefs = k->goal_end = 0;
    k->fuel = 1000000;
    if (byte(k) != 'K' || byte(k) != 1) return 0;
    unsigned n = byte(k);
    for (; k->ndefs < n; ++k->ndefs) {
        k->defs[k->ndefs] = read_term(k, 0, K1_DEPTH);
        if (k->failed) return 0;
    }
    Judgment goal = read_term(k, 0, K1_DEPTH);
    if (k->failed || k->nodes[goal.type].op != TYPE) return 0;
    k->goal_end = k->pos;
    Judgment proof = read_term(k, 0, K1_DEPTH);
    return !k->failed && k->pos == size && proof.type == goal.term;
}
