#include "kernel.h"
static uint32_t bit(unsigned i) { return UINT32_C(1) << i; }
static int same(Clause a, Clause b) { return a.pos == b.pos && a.neg == b.neg; }
static int single(uint32_t x) { return x && !(x & (x - 1)); }

static int unit(Clause c) { return !c.neg && single(c.pos) ? __builtin_ctz(c.pos) : -1; }

static int literal(Clause *c, unsigned id, unsigned atoms) {
    unsigned i = id & ~NEG;
    NEED(i < atoms);
    if (id & NEG) c->neg |= bit(i); else c->pos |= bit(i);
    return 1;
}

static int instance(const Goal *g, const Arena *a, Atom pattern, Atom result, unsigned formal, unsigned actual) {
    NEED(pattern.op == EQ && result.op == EQ && formal < g->objects && actual < g->objects);
    NEED(g->obj[formal].op == a->sort[formal] && a->sort[actual] == a->sort[formal]);
    // Match both roots with a single substitution, descending the DAG once.
    uint8_t map[MAX] = {0};
#define BIND(i,j) do { NEED(!map[i] || map[i] == (j)+1); map[i] = (j)+1; } while (0)
    BIND(pattern.a,result.a); BIND(pattern.b,result.b);
    for (int i = pattern.a > pattern.b ? pattern.a : pattern.b; i >= 0; --i) if (map[i]) {
        unsigned j = map[i] - 1;
        if ((unsigned)i == formal) { NEED(j == actual); continue; }
        Object x = g->obj[i], y = g->obj[j];
        if (x.op <= NIL && x.op != APP) { NEED((unsigned)i == j); continue; }
        NEED(x.op == y.op && (x.op != APP || x.symbol == y.symbol));
        BIND(x.arg,y.arg);
        if (x.op >= CONS && x.op <= CAT) BIND(x.symbol,y.symbol);
    }
#undef BIND
    return 1;
}

static int valid(const Goal *g, Arena *a) {
    if (g->objects > MAX || g->words > MAX || g->atoms > MAX || g->hyps > MAX) return 0;
    // Result, recursive argument and second operand. APP accepts any argument sort.
    static const struct Shape { uint8_t sort, left, right; } shapes[] = {
        [OBJ]={OBJ,0,0}, [NAT]={NAT,0,0}, [ZERO]={NAT,0,0}, [LIST]={LIST,0,0}, [NIL]={LIST,0,0},
        [APP]={OBJ,APP,0}, [SUCC]={NAT,NAT,0}, [CONS]={LIST,LIST,OBJ},
        [PLUS]={NAT,NAT,NAT}, [CAT]={LIST,LIST,LIST}, [LEN]={NAT,LIST,0}
    };
    for (unsigned i = 0; i < g->objects; ++i) {
        Object t = g->obj[i];
        if (!t.op || t.op > LEN) return 0;
        struct Shape k = shapes[t.op];
        if (k.left) NEED(t.arg < i && (k.left == APP || a->sort[t.arg] == k.left));
        if (k.right) NEED(t.symbol < i && a->sort[t.symbol] == k.right);
        a->sort[i] = k.sort;
    }
    a->slots = 0;
    a->width = 1;
    for (unsigned i = 0; i < g->words; ++i) {
        Word w = g->word[i];
        NEED(w.op >= VAR && w.op <= DOUBLE && (w.op != VAR || w.a < INPUTS));
        if (w.op == CONST && w.constant && w.constant != UINT64_MAX) a->width = 64;
        NEED((w.op < NOT || w.a < i) && (w.op < XOR || w.op > SUB || w.b < i));
        a->slot[i] = w.op >= ADD ? a->slots++ : CARRIES;
        NEED(a->slots <= CARRIES);
    }
    for (unsigned i = 0; i < g->atoms; ++i) {
        Atom t = g->atom[i];
        switch (t.op) {
        case PROP: case GE: break;
        case EQ: NEED(t.a < g->objects && t.b < g->objects && a->sort[t.a] == a->sort[t.b]); break;
        case PRED: NEED(t.b < g->objects); break;
        case WORD_EQ: case FLAG_EQ:
            NEED(t.a < g->words && t.b < g->words);
            if (t.op == FLAG_EQ) NEED(a->slot[t.a] != CARRIES && a->slot[t.b] != CARRIES);
            break;
        default: return 0;
        }
    }
    uint32_t used = g->goal.pos | g->goal.neg;
    for (unsigned i = 0; i < g->hyps; ++i) used |= g->hyp[i].pos | g->hyp[i].neg;
    if (g->atoms < 32 && (used >> g->atoms)) return 0;
    if (!(g->formal | g->split)) return 1;
    int j = unit(g->goal);
    NEED(j >= 0 && g->next < g->atoms);
    if (g->formal) {
        unsigned v = g->formal - 1;
        NEED(!g->split && !g->hyps && g->base < g->atoms && g->zero < g->objects && g->successor < g->objects);
        Object z = g->obj[g->zero], s = g->obj[g->successor];
        Atom t = g->atom[j];
        NEED(s.arg == v && ((z.op == ZERO && s.op == SUCC) || (z.op == NIL && s.op == CONS &&
             g->obj[s.symbol].op == OBJ && s.symbol > t.a && s.symbol > t.b)));
        return instance(g,a,t,g->atom[g->base],v,g->zero) && instance(g,a,t,g->atom[g->next],v,g->successor);
    }
    NEED(g->split <= g->hyps);
    const Atom *x = &g->atom[j], *y = &g->atom[g->next];
    if (x->op != GE || y->op != GE || x->linear[0] != y->linear[0]) return 0;
    for (int i = 1; i <= DIM; ++i)
        NEED(!x->linear[i+DIM] && !y->linear[i] && x->linear[i] == y->linear[i+DIM]);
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
        yes |= p; no |= q;
    }
    return 0;
}

/* Add weight * (c + a.x). Integer negation is -1 - c - a.x.
 * At most 64 premises plus the target, |weight| <= 255 and |term| <=
 * 2^31+1, so even the sum of absolute values is below 2^46. */
static int accumulate(const Goal *g, Clause c, int64_t weight, int64_t *sum) {
    NEED(single(c.pos | c.neg) && !(c.pos & c.neg));
    unsigned j = __builtin_ctz(c.pos | c.neg);
    NEED(g->atom[j].op == GE);
    if (c.neg) { sum[0] -= weight; weight = -weight; }
    for (int i = 0; i <= 2*DIM; ++i) sum[i] += weight * g->atom[j].linear[i];
    return 1;
}

static int farkas(const Goal *g, Clause t, const Clause *h, unsigned n, const uint8_t *weights) {
    int64_t sum[2*DIM+1] = {0};
    for (unsigned i = 0; i < n; ++i) NEED(weights[i] && accumulate(g,h[i],weights[i],sum));
    if (t.pos || t.neg) NEED(accumulate(g, t, -1, sum));
    else ++sum[0]; /* false = (-1 >= 0) */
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
    NEED(i >= 0 && g->atom[i].op == EQ);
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
    if (op == TRANS) return y.op == EQ && x.b == y.a && t.a == x.a && t.b == y.b;
    return y.op == PRED && y.a == t.a && y.b == x.a && t.b == x.b;
}

/* Each lane is a truth table of all 16 Boolean assignments, repeated twice.
   Only carries cross positions. Without mixed constants the same bit-slice
   proves all 64 positions, including both closure and the final flag. */
static int blast(const Goal *g, Arena *a, Atom t, unsigned inv) {
    static const uint32_t input[INPUTS] = {0xaaaaaaaa,0xcccccccc,0xf0f0f0f0,0xff00ff00};
    if (!(inv & 1) || inv >> bit(a->slots) || (t.op != WORD_EQ && t.op != FLAG_EQ)) return 0;
    for (unsigned bits=inv; bits; bits &= bits-1) {
        unsigned state = __builtin_ctz(bits);
        for (unsigned pos=0; pos < a->width; ++pos) {
            uint32_t out[CARRIES];
            for (unsigned i=0; i < g->words; ++i) {
                Word w = g->word[i];
                unsigned k = a->slot[i];
                uint32_t x, c = -((state >> k) & 1u);
                switch (w.op) {
                case VAR: x = input[w.a]; break;
                case CONST: x = -((w.constant >> pos) & 1u); break;
                case NOT: x = ~a->lane[w.a]; break;
                case XOR: x = a->lane[w.a] ^ a->lane[w.b]; break;
                case AND: x = a->lane[w.a] & a->lane[w.b]; break;
                case OR: x = a->lane[w.a] | a->lane[w.b]; break;
                case DOUBLE: out[k] = a->lane[w.a]; x = c; break;
                default: { /* ADD or SUB, checked by valid */
                    uint32_t y = a->lane[w.b], left = a->lane[w.a];
                    uint32_t u = w.op == SUB ? ~left : left;
                    out[k] = (u & y) | ((u ^ y) & c);
                    x = left ^ y ^ c;
                }
                }
                a->lane[i] = x;
            }
            if (t.op == WORD_EQ) NEED(a->lane[t.a] == a->lane[t.b]);
            else if (pos+1 == a->width) NEED(out[a->slot[t.a]] == out[a->slot[t.b]]);
            if (pos == 63) continue;
            uint32_t closed = 0;
            for (unsigned allowed=inv; allowed; allowed &= allowed-1) {
                unsigned j = __builtin_ctz(allowed);
                uint32_t match = UINT32_MAX;
                for (unsigned k=0; k < a->slots; ++k) match &= (j & bit(k)) ? out[k] : ~out[k];
                closed |= match;
            }
            if (~closed) return 0;
        }
    }
    return 1;
}

size_t check_goal(const Goal *g, const uint8_t *proof, size_t len, Arena *a) {
    NEED(g && proof && a && valid(g, a));
    size_t p = 0, steps = 0;
    unsigned depth = 0, saved = 0, step = 0;
    int induction = g->split || g->formal;
    Clause goal = g->formal ? (Clause){bit(g->base),0} : g->goal;
    while (p < len) {
        unsigned op = proof[p++], id = 0;
        ++steps;
        if (op == STEP) {
            NEED(!step && induction && depth == 1 && same(a->stack[0],goal));
            step = 1;
            depth = saved = 0; /* never leak base facts into the step */
            goal = (Clause){bit(g->next), 0};
            continue;
        }
        if (op == SAVE) {
            NEED(depth && saved < STACK);
            a->saved[saved++] = a->stack[--depth];
            continue;
        }
        if (op != IH) { NEED(p < len); id = proof[p++]; }
        Clause r = {0, 0};
        switch (op) {
        case IH: NEED(step); r = g->goal; break;
        case LOAD: NEED(id < saved); r = a->saved[id]; break;
        case HYP:
            NEED(id < g->hyps && (!g->split || (id >= g->split) == step));
            r = g->hyp[id];
            break;
        case RES: {
            NEED(depth >= 2 && id < g->atoms);
            Clause y = a->stack[--depth], x = a->stack[--depth];
            uint32_t pivot = bit(id);
            NEED(x.pos & y.neg & pivot);
            r.pos = (x.pos & ~pivot) | y.pos;
            r.neg = (y.neg & ~pivot) | x.neg;
            break;
        }
        case RUP: case FARKAS: {
            NEED(p < len);
            unsigned n = proof[p++];
            NEED(n <= len-p);
            if (op == RUP) {
                NEED(id <= depth);
                for (unsigned i = 0; i < n; ++i) NEED(literal(&r,proof[p+i],g->atoms));
                depth -= id;
                NEED(rup(r,a->stack+depth,id));
            } else {
                NEED(n <= depth && (id == FALSE || literal(&r,id,g->atoms)));
                depth -= n;
                NEED(farkas(g,r,a->stack+depth,n,proof+p));
            }
            p += n;
            break;
        }
        default:
            NEED(op >= REFL && op <= INST && id < g->atoms);
            if (op == INST) {
                NEED(!step && !g->hyps && depth && len-p >= 2);
                int j = unit(a->stack[--depth]);
                NEED(j >= 0 && instance(g,a,g->atom[j],g->atom[id],proof[p],proof[p+1]));
                p += 2;
            } else if (op == BLAST) {
                NEED(p < len && blast(g,a,g->atom[id],proof[p++]));
            } else {
                static const uint8_t arity[] = {[SYM]=1, [TRANS]=2, [CONG]=1, [SUBST]=2, [DEF]=0};
                unsigned n = arity[op];
                NEED(n <= depth);
                depth -= n;
                NEED(equality(g,op,g->atom[id],a->stack+depth));
            }
            r.pos = bit(id);
        }
        NEED(depth < STACK);
        a->stack[depth++] = r;
    }
    return induction == (int)step && depth == 1 && same(a->stack[0],goal) ? steps : 0;
}
