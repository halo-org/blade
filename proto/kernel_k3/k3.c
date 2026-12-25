#include "k3.h"

/* Compact little-endian external statement; decode only the used rows.
 * The kernel validates indices, sorts and acyclicity before any use. */
typedef struct { const uint8_t *p; size_t left; } Input;

static uint64_t take(Input *in, unsigned bytes) {
    if (bytes > in->left) {
        in->p = NULL;
        in->left = 0;
        return 0;
    }
    uint64_t x = 0;
    for (unsigned j = 0; j < bytes; ++j) x |= (uint64_t)*in->p++ << (8*j);
    in->left -= bytes;
    return x;
}

int k3_decode(K3Goal *g, const uint8_t *wire, size_t n) {
    if (!wire || !g) return 0;
    Input in = {wire, n};
    g->objects = take(&in, 1);
    g->words = take(&in, 1);
    g->atoms = take(&in, 1);
    g->hyps = take(&in, 1);
    g->split = take(&in, 1);
    g->next = take(&in, 1);
    if (g->objects > K3_MAX || g->words > K3_MAX ||
        g->atoms > K3_MAX || g->hyps > K3_MAX) return 0;
    for (unsigned i = 0; i < g->objects; ++i) {
        g->obj[i].op = take(&in, 1);
        g->obj[i].symbol = take(&in, 1);
        g->obj[i].arg = take(&in, 1);
    }
    for (unsigned i = 0; i < g->words; ++i) {
        K3Word *w = &g->word[i];
        w->op = take(&in, 1);
        w->a = take(&in, 1);
        w->b = take(&in, 1);
        w->constant = w->op == K3_CONST ? take(&in, 8) : 0;
    }
    for (unsigned i = 0; i < g->atoms; ++i) {
        K3Atom *t = &g->atom[i];
        t->op = take(&in, 1);
        t->a = take(&in, 1);
        t->b = take(&in, 1);
        if (t->op == K3_GE) for (int j = 0; j <= 2*K3_DIM; ++j) {
            int64_t x = (int64_t)take(&in, 4);
            if (x > INT32_MAX) x -= INT64_C(1) << 32;
            t->linear[j] = (int32_t)x;
        }
    }
    unsigned width = (g->atoms + 7) / 8;
    for (unsigned i = 0; i <= g->hyps; ++i) {
        K3Clause *c = i == g->hyps ? &g->goal : &g->hyp[i];
        c->pos = take(&in, width);
        c->neg = take(&in, width);
    }
    return in.p && !in.left;
}

static uint32_t bit(unsigned i) { return UINT32_C(1) << i; }
static int same(K3Clause a, K3Clause b) { return a.pos == b.pos && a.neg == b.neg; }
static int single(uint32_t x) { return x && !(x & (x - 1)); }

static int unit(K3Clause c) {
    if (c.neg || !single(c.pos)) return -1;
    int i = 0;
    while (c.pos >>= 1) ++i;
    return i;
}

static int literal(K3Clause *c, unsigned id, unsigned atoms) {
    unsigned i = id & ~K3_NEG;
    if (i >= atoms) return 0;
    if (id & K3_NEG) c->neg |= bit(i);
    else c->pos |= bit(i);
    return 1;
}

static int valid(const K3Goal *g, K3Arena *a) {
    if (g->objects > K3_MAX || g->words > K3_MAX ||
        g->atoms > K3_MAX || g->hyps > K3_MAX) return 0;
    for (unsigned i = 0; i < g->objects; ++i) {
        K3Object t = g->obj[i];
        if (t.op != K3_OBJ && !(t.op == K3_APP && t.arg < i)) return 0;
    }
    unsigned states = 0;
    for (unsigned i = 0; i < g->words; ++i) {
        K3Word w = g->word[i];
        if (w.op < K3_VAR || w.op > K3_DOUBLE) return 0;
        if (w.op == K3_VAR && w.a >= K3_INPUTS) return 0;
        if (w.op >= K3_NOT && w.a >= i) return 0;
        if (w.op >= K3_XOR && w.op <= K3_SUB && w.b >= i) return 0;
        a->slot[i] = K3_CARRIES;
        if (w.op >= K3_ADD) {
            if (states == K3_CARRIES) return 0;
            a->slot[i] = states++;
        }
    }
    for (unsigned i = 0; i < g->atoms; ++i) {
        K3Atom t = g->atom[i];
        switch (t.op) {
        case K3_PROP: case K3_GE: break;
        case K3_EQ: if (t.a >= g->objects || t.b >= g->objects) return 0;
            break;
        case K3_PRED: if (t.b >= g->objects) return 0;
            break;
        case K3_WORD_EQ: case K3_FLAG_EQ:
            if (t.a >= g->words || t.b >= g->words) return 0;
            if (t.op == K3_FLAG_EQ && (a->slot[t.a] == K3_CARRIES ||
                                      a->slot[t.b] == K3_CARRIES)) return 0;
            break;
        default: return 0;
        }
    }
    uint32_t used = g->goal.pos | g->goal.neg;
    for (unsigned i = 0; i < g->hyps; ++i) used |= g->hyp[i].pos | g->hyp[i].neg;
    if (g->atoms < 32 && (used >> g->atoms)) return 0;
    if (!g->split) return 1;
    int j = unit(g->goal);
    if (j < 0 || g->split > g->hyps || g->next >= g->atoms) return 0;
    const K3Atom *x = &g->atom[j], *y = &g->atom[g->next];
    if (x->op != K3_GE || y->op != K3_GE || x->linear[0] != y->linear[0]) return 0;
    for (int i = 1; i <= K3_DIM; ++i)
        if (x->linear[i+K3_DIM] || y->linear[i] || x->linear[i] != y->linear[i+K3_DIM])
            return 0;
    return 1;
}

/* Check an ordered reverse unit propagation witness, ending in conflict. */
static int rup(K3Clause target, const K3Clause *h, unsigned n) {
    uint32_t yes = target.neg, no = target.pos;
    for (unsigned i = 0; i < n; ++i) {
        if ((h[i].pos & yes) || (h[i].neg & no)) return 0;
        uint32_t p = h[i].pos & ~no, q = h[i].neg & ~yes;
        if (i + 1 == n) return !p && !q;
        if (!(p ? single(p) && !q : single(q))) return 0;
        yes |= p;
        no |= q;
    }
    return 0;
}

/* Add weight * (c + a.x). Integer negation is -1 - c - a.x.
 * At most 64 premises plus the target, |weight| <= 255 and |term| <=
 * 2^31+1, so even the sum of absolute values is below 2^46. */
static int accumulate(const K3Goal *g, K3Clause c, int64_t weight, int64_t *sum) {
    int j = unit(c);
    if (j < 0) {
        j = unit((K3Clause){c.neg, c.pos});
        if (j < 0) return 0;
        sum[0] -= weight;
        weight = -weight;
    }
    if (g->atom[j].op != K3_GE) return 0;
    for (int i = 0; i <= 2*K3_DIM; ++i) sum[i] += weight * g->atom[j].linear[i];
    return 1;
}

static int farkas(const K3Goal *g, K3Clause t, const K3Clause *h,
                  unsigned n, const uint8_t *weights) {
    int64_t sum[2*K3_DIM+1] = {0};
    for (unsigned i = 0; i < n; ++i)
        if (!weights[i] || !accumulate(g, h[i], weights[i], sum)) return 0;
    if (t.pos || t.neg) {
        if (!accumulate(g, t, -1, sum)) return 0;
    } else ++sum[0]; /* false = (-1 >= 0) */
    for (int i = 1; i <= 2*K3_DIM; ++i) if (sum[i]) return 0;
    return sum[0] <= 0;
}

static int equality(const K3Goal *g, unsigned op, K3Atom t, const K3Clause *h) {
    if (t.op != (op == K3_SUBST ? K3_PRED : K3_EQ)) return 0;
    if (op == K3_REFL) return t.a == t.b;
    int i = unit(h[0]);
    if (i < 0 || g->atom[i].op != K3_EQ) return 0;
    K3Atom x = g->atom[i];
    if (op == K3_SYM) return x.a == t.b && x.b == t.a;
    if (op == K3_CONG) {
        K3Object a = g->obj[t.a], b = g->obj[t.b];
        return a.op == K3_APP && b.op == K3_APP && a.symbol == b.symbol &&
               a.arg == x.a && b.arg == x.b;
    }
    int j = unit(h[1]);
    if (j < 0) return 0;
    K3Atom y = g->atom[j];
    if (op == K3_TRANS)
        return y.op == K3_EQ && x.b == y.a && t.a == x.a && t.b == y.b;
    return y.op == K3_PRED && y.a == t.a && y.b == x.a && t.b == x.b;
}

/* Bit-serial induction. Bit s of the certificate admits carry tuple s
 * (one bit per ADD/SUB/DOUBLE, in DAG order). Tuple 0 starts the word.
 * Each uint64_t lane evaluates the same input assignment at all 64 bit
 * positions in parallel, with position-specific constants. Enumerating
 * assignments locally is sufficient: only carries cross bit boundaries. */
static int blast(const K3Goal *g, K3Arena *a, K3Atom t, unsigned inv) {
    if (!(inv & 1) || (t.op != K3_WORD_EQ && t.op != K3_FLAG_EQ)) return 0;
    unsigned inputs = 0, slots = 0;
    for (unsigned i = 0; i < g->words; ++i) {
        K3Word w = g->word[i];
        if (w.op == K3_VAR && w.a >= inputs) inputs = w.a + 1;
        if (w.op >= K3_ADD) ++slots;
    }
    unsigned states = bit(slots);
    if (inv >> states) return 0;
    for (unsigned s = 0; s < states; ++s) if (inv & bit(s)) {
        for (unsigned v = 0; v < bit(inputs); ++v) {
            uint64_t out[K3_CARRIES];
            for (unsigned i = 0; i < g->words; ++i) {
                K3Word w = g->word[i];
                uint64_t x = w.op >= K3_NOT ? a->lane[w.a] : 0;
                uint64_t y = w.op >= K3_XOR && w.op <= K3_SUB ? a->lane[w.b] : 0;
                unsigned k = a->slot[i];
                uint64_t c = (s & bit(k)) ? UINT64_MAX : 0;
                switch (w.op) {
                case K3_VAR: x = (v & bit(w.a)) ? UINT64_MAX : 0; break;
                case K3_CONST: x = w.constant; break;
                case K3_NOT: x = ~x; break;
                case K3_XOR: x ^= y; break;
                case K3_AND: x &= y; break;
                case K3_OR: x |= y; break;
                case K3_DOUBLE: out[k] = x; x = c; break;
                case K3_ADD: case K3_SUB: {
                    uint64_t u = w.op == K3_SUB ? ~x : x;
                    out[k] = (u & y) | ((u ^ y) & c);
                    x ^= y ^ c;
                    break;
                }
                default: return 0;
                }
                a->lane[i] = x;
            }
            if (t.op == K3_WORD_EQ) {
                if (a->lane[t.a] != a->lane[t.b]) return 0;
            } else if ((out[a->slot[t.a]] ^ out[a->slot[t.b]]) >> 63) return 0;
            uint64_t closed = 0;
            for (unsigned j = 0; j < states; ++j) if (inv & bit(j)) {
                uint64_t match = UINT64_MAX;
                for (unsigned k = 0; k < slots; ++k)
                    match &= (j & bit(k)) ? out[k] : ~out[k];
                closed |= match;
            }
            if (~closed & (UINT64_MAX >> 1)) return 0;
        }
    }
    return 1;
}

size_t k3_check(const K3Goal *g, const uint8_t *proof, size_t len, K3Arena *a) {
    if (!g || !proof || !a || !valid(g, a)) return 0;
    size_t p = 0, steps = 0;
    unsigned depth = 0, saved = 0, step = 0;
    K3Clause goal = g->goal;
    while (p < len) {
        ++steps;
        unsigned op = proof[p++];
        if (op == K3_STEP) {
            if (step || !g->split || depth != 1 || !same(a->stack[0], goal)) return 0;
            step = 1;
            depth = saved = 0; /* never leak base facts into the step */
            goal = (K3Clause){bit(g->next), 0};
            continue;
        }
        if (op == K3_SAVE) {
            if (!depth || saved == K3_STACK) return 0;
            a->saved[saved++] = a->stack[--depth];
            continue;
        }
        K3Clause r = {0, 0};
        unsigned id = 0;
        if (op != K3_IH) {
            if (p == len) return 0;
            id = proof[p++];
        }
        switch (op) {
        case K3_IH:
            if (!step) return 0;
            r = g->goal;
            break;
        case K3_HYP:
            if (id >= g->hyps || (g->split && ((id >= g->split) != step))) return 0;
            r = g->hyp[id];
            break;
        case K3_LOAD:
            if (id >= saved) return 0;
            r = a->saved[id];
            break;
        case K3_RES: {
            if (depth < 2 || id >= g->atoms) return 0;
            K3Clause y = a->stack[--depth], x = a->stack[--depth];
            uint32_t pivot = bit(id);
            if (!(x.pos & y.neg & pivot)) return 0;
            r.pos = (x.pos & ~pivot) | y.pos;
            r.neg = (y.neg & ~pivot) | x.neg;
            break;
        }
        case K3_RUP: {
            if (id > depth || p == len) return 0;
            unsigned k = proof[p++];
            if (k > len-p) return 0;
            for (unsigned i = 0; i < k; ++i)
                if (!literal(&r, proof[p++], g->atoms)) return 0;
            depth -= id;
            if (!rup(r, a->stack + depth, id)) return 0;
            break;
        }
        case K3_FARKAS: {
            if (p == len || (id != K3_FALSE && !literal(&r, id, g->atoms))) return 0;
            unsigned n = proof[p++];
            if (n > depth || n > len-p) return 0;
            depth -= n;
            if (!farkas(g, r, a->stack + depth, n, proof+p)) return 0;
            p += n;
            break;
        }
        case K3_REFL: case K3_SYM: case K3_TRANS: case K3_CONG: case K3_SUBST: {
            unsigned n = op == K3_REFL ? 0 : (op == K3_TRANS || op == K3_SUBST ? 2 : 1);
            if (id >= g->atoms || n > depth) return 0;
            depth -= n;
            if (!equality(g, op, g->atom[id], a->stack + depth)) return 0;
            r.pos = bit(id);
            break;
        }
        case K3_BLAST:
            if (p == len || id >= g->atoms || !blast(g, a, g->atom[id], proof[p++])) return 0;
            r.pos = bit(id);
            break;
        default: return 0;
        }
        if (depth == K3_STACK) return 0;
        a->stack[depth++] = r;
    }
    if (!!g->split != step || depth != 1 || !same(a->stack[0], goal)) return 0;
    return steps;
}
