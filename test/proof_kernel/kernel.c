#include "kernel.h"
static uint32_t bit(unsigned i) { return UINT32_C(1) << i; }
static int same(Clause a, Clause b) { return a.pos == b.pos && a.neg == b.neg; }
static int single(uint32_t x) { return x && !(x & (x - 1)); }

static int unit(Clause c) {
    if (c.neg || !single(c.pos)) return -1;
    return __builtin_ctz(c.pos);
}

static int literal(Clause *c, unsigned id, unsigned atoms) {
    unsigned i = id & ~NEG;
    if (i >= atoms) return 0;
    if (id & NEG) c->neg |= bit(i);
    else c->pos |= bit(i);
    return 1;
}

static int instance(const Goal *g, const Arena *a, Atom pattern, Atom result,
                    unsigned formal, unsigned actual) {
    if (pattern.op != EQ || result.op != EQ || formal >= g->objects || actual >= g->objects ||
        g->obj[formal].op != a->sort[formal] || a->sort[actual] != a->sort[formal]) return 0;
    // Match both roots with a single substitution, descending the DAG once.
    uint8_t map[MAX] = {0};
    map[pattern.a] = result.a + 1;
    if (pattern.a == pattern.b && result.a != result.b) return 0;
    map[pattern.b] = result.b + 1;
    for (int i = g->objects - 1; i >= 0; --i) if (map[i]) {
        unsigned j = map[i] - 1;
        if ((unsigned)i == formal) { if (j != actual) return 0; continue; }
        Object x = g->obj[i], y = g->obj[j];
        if (x.op <= NIL && x.op != APP) { if ((unsigned)i != j) return 0; continue; }
        if (x.op == APP && x.symbol != y.symbol) return 0;
        if (x.op != y.op || (map[x.arg] && map[x.arg] != y.arg + 1)) return 0;
        map[x.arg] = y.arg + 1;
        if (x.op >= CONS && x.op <= CAT) {
            if (map[x.symbol] && map[x.symbol] != y.symbol + 1) return 0;
            map[x.symbol] = y.symbol + 1;
        }
    }
    return 1;
}

static int valid(const Goal *g, Arena *a) {
    if (g->objects > MAX || g->words > MAX ||
        g->atoms > MAX || g->hyps > MAX) return 0;
    for (unsigned i = 0; i < g->objects; ++i) {
        Object t = g->obj[i];
        unsigned k = t.op;
        if (k < OBJ || k > LEN) return 0;
        a->sort[i] = k == OBJ || k == APP ? OBJ :
                     k == LIST || k == NIL || k == CONS || k == CAT ? LIST : NAT;
        if (k == APP && t.arg >= i) return 0;
        if (k >= SUCC && (t.arg >= i || a->sort[t.arg] != (k == PLUS || k == SUCC ? NAT : LIST))) return 0;
        if (k >= CONS && k <= CAT && (t.symbol >= i ||
            a->sort[t.symbol] != (k == CONS ? OBJ : a->sort[i]))) return 0;
    }
    unsigned states = 0;
    for (unsigned i = 0; i < g->words; ++i) {
        Word w = g->word[i];
        if (w.op < VAR || w.op > DOUBLE) return 0;
        if (w.op == VAR && w.a >= INPUTS) return 0;
        if (w.op >= NOT && w.a >= i) return 0;
        if (w.op >= XOR && w.op <= SUB && w.b >= i) return 0;
        a->slot[i] = CARRIES;
        if (w.op >= ADD) {
            if (states == CARRIES) return 0;
            a->slot[i] = states++;
        }
    }
    for (unsigned i = 0; i < g->atoms; ++i) {
        Atom t = g->atom[i];
        switch (t.op) {
        case PROP: case GE: break;
        case EQ: if (t.a >= g->objects || t.b >= g->objects || a->sort[t.a] != a->sort[t.b]) return 0;
            break;
        case PRED: if (t.b >= g->objects) return 0;
            break;
        case WORD_EQ: case FLAG_EQ:
            if (t.a >= g->words || t.b >= g->words) return 0;
            if (t.op == FLAG_EQ && (a->slot[t.a] == CARRIES ||
                                      a->slot[t.b] == CARRIES)) return 0;
            break;
        default: return 0;
        }
    }
    uint32_t used = g->goal.pos | g->goal.neg;
    for (unsigned i = 0; i < g->hyps; ++i) used |= g->hyp[i].pos | g->hyp[i].neg;
    if (g->atoms < 32 && (used >> g->atoms)) return 0;
    int j = unit(g->goal);
    if (g->formal) {
        unsigned v = g->formal - 1;
        if (j < 0 || g->split || g->hyps || g->base >= g->atoms || g->next >= g->atoms ||
            g->zero >= g->objects || g->successor >= g->objects || v >= g->objects) return 0;
        Object z = g->obj[g->zero], s = g->obj[g->successor];
        Atom t = g->atom[j];
        if (s.arg != v || !((z.op == ZERO && s.op == SUCC) ||
            (z.op == NIL && s.op == CONS && g->obj[s.symbol].op == OBJ &&
             s.symbol > t.a && s.symbol > t.b))) return 0;
        return instance(g,a,t,g->atom[g->base],v,g->zero) && instance(g,a,t,g->atom[g->next],v,g->successor);
    }
    if (!g->split) return 1;
    if (j < 0 || g->split > g->hyps || g->next >= g->atoms) return 0;
    const Atom *x = &g->atom[j], *y = &g->atom[g->next];
    if (x->op != GE || y->op != GE || x->linear[0] != y->linear[0]) return 0;
    for (int i = 1; i <= DIM; ++i)
        if (x->linear[i+DIM] || y->linear[i] || x->linear[i] != y->linear[i+DIM])
            return 0;
    return 1;
}

/* Check an ordered reverse unit propagation witness, ending in conflict. */
static int rup(Clause target, const Clause *h, unsigned n) {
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
static int accumulate(const Goal *g, Clause c, int64_t weight, int64_t *sum) {
    int j = unit(c);
    if (j < 0) {
        j = unit((Clause){c.neg, c.pos});
        if (j < 0) return 0;
        sum[0] -= weight;
        weight = -weight;
    }
    if (g->atom[j].op != GE) return 0;
    for (int i = 0; i <= 2*DIM; ++i) sum[i] += weight * g->atom[j].linear[i];
    return 1;
}

static int farkas(const Goal *g, Clause t, const Clause *h,
                  unsigned n, const uint8_t *weights) {
    int64_t sum[2*DIM+1] = {0};
    for (unsigned i = 0; i < n; ++i)
        if (!weights[i] || !accumulate(g, h[i], weights[i], sum)) return 0;
    if (t.pos || t.neg) {
        if (!accumulate(g, t, -1, sum)) return 0;
    } else ++sum[0]; /* false = (-1 >= 0) */
    for (int i = 1; i <= 2*DIM; ++i) if (sum[i]) return 0;
    return sum[0] <= 0;
}

static int equality(const Goal *g, unsigned op, Atom t, const Clause *h) {
    if (t.op != (op == SUBST ? PRED : EQ)) return 0;
    if (op == REFL) return t.a == t.b;
    if (op == DEF) {
        Object f = g->obj[t.a], r = g->obj[t.b];
        if (f.op != PLUS && f.op != CAT && f.op != LEN) return 0;
        Object x = g->obj[f.arg];
        if (x.op == ZERO || x.op == NIL) return f.op == LEN ? r.op == ZERO : t.b == f.symbol;
        if ((x.op != SUCC && x.op != CONS) || r.op != (f.op == CAT ? CONS : SUCC)) return 0;
        Object inner = g->obj[r.arg];
        return inner.op == f.op && inner.arg == x.arg && (f.op == LEN || inner.symbol == f.symbol) &&
               (r.op != CONS || r.symbol == x.symbol);
    }
    int i = unit(h[0]);
    if (i < 0 || g->atom[i].op != EQ) return 0;
    Atom x = g->atom[i];
    if (op == SYM) return x.a == t.b && x.b == t.a;
    if (op == CONG) {
        Object a = g->obj[t.a], b = g->obj[t.b];
        return (a.op == APP || a.op >= SUCC) && a.op == b.op && a.symbol == b.symbol &&
               a.arg == x.a && b.arg == x.b;
    }
    int j = unit(h[1]);
    if (j < 0) return 0;
    Atom y = g->atom[j];
    if (op == TRANS)
        return y.op == EQ && x.b == y.a && t.a == x.a && t.b == y.b;
    return y.op == PRED && y.a == t.a && y.b == x.a && t.b == x.b;
}

/* Bit-serial induction. Bit s of the certificate admits carry tuple s
 * (one bit per ADD/SUB/DOUBLE, in DAG order). Tuple 0 starts the word.
 * Each uint64_t lane evaluates the same input assignment at all 64 bit
 * positions in parallel, with position-specific constants. Enumerating
 * assignments locally is sufficient: only carries cross bit boundaries. */
static int blast(const Goal *g, Arena *a, Atom t, unsigned inv) {
    if (!(inv & 1) || (t.op != WORD_EQ && t.op != FLAG_EQ)) return 0;
    unsigned inputs = 0, slots = 0;
    for (unsigned i = 0; i < g->words; ++i) {
        Word w = g->word[i];
        if (w.op == VAR && w.a >= inputs) inputs = w.a + 1;
        if (w.op >= ADD) ++slots;
    }
    unsigned states = bit(slots);
    if (inv >> states) return 0;
    for (unsigned s = 0; s < states; ++s) if (inv & bit(s)) {
        for (unsigned v = 0; v < bit(inputs); ++v) {
            uint64_t out[CARRIES];
            for (unsigned i = 0; i < g->words; ++i) {
                Word w = g->word[i];
                uint64_t x = w.op >= NOT ? a->lane[w.a] : 0;
                uint64_t y = w.op >= XOR && w.op <= SUB ? a->lane[w.b] : 0;
                unsigned k = a->slot[i];
                uint64_t c = (s & bit(k)) ? UINT64_MAX : 0;
                switch (w.op) {
                case VAR: x = (v & bit(w.a)) ? UINT64_MAX : 0; break;
                case CONST: x = w.constant; break;
                case NOT: x = ~x; break;
                case XOR: x ^= y; break;
                case AND: x &= y; break;
                case OR: x |= y; break;
                case DOUBLE: out[k] = x; x = c; break;
                case ADD: case SUB: {
                    uint64_t u = w.op == SUB ? ~x : x;
                    out[k] = (u & y) | ((u ^ y) & c);
                    x ^= y ^ c;
                    break;
                }
                default: return 0;
                }
                a->lane[i] = x;
            }
            if (t.op == WORD_EQ) {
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

size_t check_goal(const Goal *g, const uint8_t *proof, size_t len, Arena *a) {
    if (!g || !proof || !a || !valid(g, a)) return 0;
    size_t p = 0, steps = 0;
    unsigned depth = 0, saved = 0, step = 0;
    int induction = g->split || g->formal;
    Clause goal = g->formal ? (Clause){bit(g->base),0} : g->goal;
    while (p < len) {
        ++steps;
        unsigned op = proof[p++];
        if (op == STEP) {
            if (step || !induction || depth != 1 || !same(a->stack[0], goal)) return 0;
            step = 1;
            depth = saved = 0; /* never leak base facts into the step */
            goal = (Clause){bit(g->next), 0};
            continue;
        }
        if (op == SAVE) {
            if (!depth || saved == STACK) return 0;
            a->saved[saved++] = a->stack[--depth];
            continue;
        }
        Clause r = {0, 0};
        unsigned id = 0;
        if (op != IH) {
            if (p == len) return 0;
            id = proof[p++];
        }
        switch (op) {
        case IH:
            if (!step) return 0;
            r = g->goal;
            break;
        case HYP:
            if (id >= g->hyps || (g->split && ((id >= g->split) != step))) return 0;
            r = g->hyp[id];
            break;
        case LOAD:
            if (id >= saved) return 0;
            r = a->saved[id];
            break;
        case RES: {
            if (depth < 2 || id >= g->atoms) return 0;
            Clause y = a->stack[--depth], x = a->stack[--depth];
            uint32_t pivot = bit(id);
            if (!(x.pos & y.neg & pivot)) return 0;
            r.pos = (x.pos & ~pivot) | y.pos;
            r.neg = (y.neg & ~pivot) | x.neg;
            break;
        }
        case RUP: {
            if (id > depth || p == len) return 0;
            unsigned k = proof[p++];
            if (k > len-p) return 0;
            for (unsigned i = 0; i < k; ++i)
                if (!literal(&r, proof[p++], g->atoms)) return 0;
            depth -= id;
            if (!rup(r, a->stack + depth, id)) return 0;
            break;
        }
        case FARKAS: {
            if (p == len || (id != FALSE && !literal(&r, id, g->atoms))) return 0;
            unsigned n = proof[p++];
            if (n > depth || n > len-p) return 0;
            depth -= n;
            if (!farkas(g, r, a->stack + depth, n, proof+p)) return 0;
            p += n;
            break;
        }
        case INST: {
            if (step || g->hyps || id >= g->atoms || len-p < 2 || !depth) return 0;
            int j = unit(a->stack[--depth]);
            if (j < 0 || !instance(g,a,g->atom[j],g->atom[id],proof[p],proof[p+1])) return 0;
            p += 2; r.pos = bit(id);
            break;
        }
        case DEF: case REFL: case SYM: case TRANS: case CONG: case SUBST: {
            unsigned n = op == REFL || op == DEF ? 0 : (op == TRANS || op == SUBST ? 2 : 1);
            if (id >= g->atoms || n > depth) return 0;
            depth -= n;
            if (!equality(g, op, g->atom[id], a->stack + depth)) return 0;
            r.pos = bit(id);
            break;
        }
        case BLAST:
            if (p == len || id >= g->atoms || !blast(g, a, g->atom[id], proof[p++])) return 0;
            r.pos = bit(id);
            break;
        default: return 0;
        }
        if (depth == STACK) return 0;
        a->stack[depth++] = r;
    }
    if (induction != (int)step || depth != 1 || !same(a->stack[0], goal)) return 0;
    return steps;
}
