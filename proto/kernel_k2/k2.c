#include "k2.h"

typedef struct k2_arena Arena;
typedef struct k2_node Node;
typedef struct k2_slot Slot;
typedef k2_id Id;

enum { BOOL_NODE = K_LIMIT, IND_NODE, BOUND };

/* Collision-checked hash consing makes (alpha) equality an ID test.
 * Only checked constructors below can create nodes. Slot IDs and node
 * IDs are separate: internal proof results need not be serialized. */
static Id intern(Arena *s, Id op, Id a, Id b, Id type, Id depth, int closed, int ground) {
    if (depth > K_DEPTH) return 0;
    uint32_t hash = (op * 31337u + a) * 16777619u + b;
    Id *bucket = &s->buckets[(hash ^ (hash >> 16)) & 65535u];
    for (Id i = *bucket; i; i = s->node[i].next) {
        if (!s->fuel) return 0;
        --s->fuel;
        Node *p = &s->node[i];
        if (p->op == op && p->a == a && p->b == b) return i;
    }
    if (s->count == K_CAP) return 0;
    Id i = s->count++;
    s->node[i] = (Node){op, a, b, type, depth, *bucket, closed, ground};
    *bucket = i;
    return i;
}

static Id pair_node(Arena *s, Id op, Id a, Id b, Id type) {
    Node x = s->node[a], y = s->node[b];
    Id depth = 1 + (x.depth > y.depth ? x.depth : y.depth);
    return intern(s, op, a, b, type, depth, x.closed && y.closed, x.ground && y.ground);
}

static Id arrow(Arena *s, Id a, Id b) {
    if (!a || !b) return 0;
    return pair_node(s, K_ARROW, a, b, 0);
}

static Id variable(Arena *s, Id op, Id name, Id type) {
    if (!type) return 0;
    return intern(s, op, name, type, type, 1, op == BOUND, s->node[type].ground);
}

static Id eqc(Arena *s, Id a) {
    Id type = arrow(s, a, arrow(s, a, K_BOOL));
    if (!type) return 0;
    return intern(s, K_EQC, a, 0, type, 1, 1, s->node[a].ground);
}

static Id app(Arena *s, Id f, Id x) {
    Node type = s->node[s->node[f].type];
    if (type.op != K_ARROW || type.a != s->node[x].type) return 0;
    return pair_node(s, K_APP, f, x, type.b);
}

static Id eq(Arena *s, Id a, Id b) {
    return app(s, app(s, eqc(s, s->node[a].type), a), b);
}

static Id lam(Arena *s, Id domain, Id body) {
    Id type = arrow(s, domain, s->node[body].type);
    if (!type) return 0;
    return pair_node(s, K_LAM, domain, body, type);
}

/* Free variables are (name,type) pairs. Bound variables are de Bruijn
 * indices, never exposed on the wire. Substituends come from top-level
 * slots and have no escaping indices, even when their types coalesce. */
static Id subst(Arena *s, Id t, Id rule, Id from, Id to, Id under) {
    if (!s->fuel) return 0;
    --s->fuel;
    Node n = s->node[t];
    if (rule == K_INST_TYPE) {
        if (n.ground) return t;
    } else if (rule != K_BETA && n.closed) return t;
    if (rule == K_LAM && t == from) return variable(s, BOUND, under, n.type);
    if ((rule == K_INST || rule == K_INST_TYPE) && t == from) return to;
    if (rule == K_BETA && n.op == BOUND && n.a == under) return to;
    Id a = n.a, b = n.b;
    if (n.op == K_APP || (rule == K_INST_TYPE && (n.op == K_ARROW || n.op == K_LAM || n.op == K_EQC)))
        a = subst(s, a, rule, from, to, under);
    if (n.op == K_APP || n.op == K_LAM ||
        (rule == K_INST_TYPE && (n.op == K_ARROW || n.op == K_VAR || n.op == BOUND)))
        b = subst(s, b, rule, from, to, under + (n.op == K_LAM));
    if (a == n.a && b == n.b) return t;
    switch (n.op) {
    case K_APP: return app(s, a, b);
    case K_LAM: return lam(s, a, b);
    case K_ARROW: return arrow(s, a, b);
    case K_EQC: return eqc(s, a);
    default: return variable(s, n.op, a, b);
    }
}

static Id abstract(Arena *s, Id var, Id body) {
    if (s->node[var].op != K_VAR) return 0;
    return lam(s, s->node[var].type, subst(s, body, K_LAM, var, 0, 0));
}

static int split(Arena *s, Id t, Id *x, Id *y) {
    Node n = s->node[t];
    if (n.op != K_APP) return 0;
    Node f = s->node[n.a];
    if (f.op != K_APP || s->node[f.a].op != K_EQC) return 0;
    *x = f.b;
    *y = n.b;
    return 1;
}

/* At most 64 distinct hypotheses over the life of one certificate. */
static uint64_t bit(Arena *s, Id t, int create) {
    for (unsigned i = 0; i < 64; ++i) {
        if (!s->assumptions[i] && create) s->assumptions[i] = t;
        if (s->assumptions[i] == t) return UINT64_C(1) << i;
    }
    return 0;
}

static Id infer(Arena *s, Id op, Slot x, Slot y, Slot z, uint64_t *out) {
    Id p = x.value, q = y.value, r = z.value, a, b, c, d;
    uint64_t h = x.assumptions | y.assumptions;
    *out = h;
    switch (op) {
    case K_UNFOLD:
        if (s->node[p].op != K_DEF) return 0;
        return eq(s, p, s->node[p].a);
    case K_REFL: return eq(s, p, p);
    case K_TRANS:
    case K_MK_COMB:
        if (!split(s, p, &a, &b) || !split(s, q, &c, &d)) return 0;
        if (op == K_TRANS) return b == c ? eq(s, a, d) : 0;
        return eq(s, app(s, a, c), app(s, b, d));
    case K_ABS:
        if (!split(s, q, &a, &b)) return 0;
        for (unsigned i = 0; h; ++i, h >>= 1) {
            Id t = s->assumptions[i];
            if ((h & 1) && subst(s, t, K_LAM, p, 0, 0) != t) return 0;
        }
        return eq(s, abstract(s, p, a), abstract(s, p, b));
    case K_BETA: {
        Node t = s->node[p];
        if (t.op != K_APP) return 0;
        Node f = s->node[t.a];
        if (f.op != K_LAM) return 0;
        return eq(s, p, subst(s, f.b, K_BETA, 0, t.b, 0));
    }
    case K_ASSUME:
        if (s->node[p].type != K_BOOL || !(*out = bit(s, p, 1))) return 0;
        return p;
    case K_EQ_MP:
        if (!split(s, p, &a, &b) || a != q) return 0;
        return b;
    case K_DEDUCT_ANTISYM:
        *out = (x.assumptions & ~bit(s, q, 0)) | (y.assumptions & ~bit(s, p, 0));
        return eq(s, p, q);
    case K_INST:
    case K_INST_TYPE:
        if (op == K_INST && (s->node[q].op != K_VAR || s->node[q].type != s->node[r].type)) return 0;
        if (op == K_INST_TYPE && s->node[q].op != K_TVAR) return 0;
        *out = 0;
        for (unsigned i = 0; h; ++i, h >>= 1) if (h & 1) {
            Id t = subst(s, s->assumptions[i], op, q, r, 0);
            uint64_t m;
            if (!t || !(m = bit(s, t, 1))) return 0;
            *out |= m;
        }
        return subst(s, p, op, q, r, 0);
    default: return 0;
    }
}

static int run(Arena *s, const uint8_t *buf, size_t n, int statement) {
    static const char formats[][4] = K2_FORMATS;
    while (n) {
        Id op = *buf++;
        --n;
        if (!op || op >= K_LIMIT || s->used == K_CAP) return 0;
        Slot arg[3] = {0};
        for (unsigned i = 0; formats[op][i]; ++i) {
            if (n < 2) return 0;
            Id ref = buf[0] | (buf[1] << 8);
            buf += 2;
            n -= 2;
            char k = formats[op][i];
            if (k == 'n') arg[i].value = ref;
            else {
                if (!ref || ref >= s->used || s->slot[ref].kind != k) return 0;
                arg[i] = s->slot[ref];
            }
        }
        Id a = arg[0].value, b = arg[1].value, val;
        char kind = op <= K_ARROW ? 't' : 'e';
        uint64_t hyp = 0;
        switch (op) {
        case K_TVAR: val = intern(s, op, a, 0, 0, 1, 1, 0); break;
        case K_ARROW: val = arrow(s, a, b); break;
        case K_VAR: val = variable(s, K_VAR, a, b); break;
        case K_EQC: val = eqc(s, a); break;
        case K_APP: val = app(s, a, b); break;
        case K_LAM: val = abstract(s, a, b); break;
        case K_DEF:
            /* Fresh monomorphic constants. Even hidden type variables
             * (e.g. in the domain of an equality) are forbidden. */
            if (!statement || !s->node[a].closed || !s->node[a].ground) return 0;
            val = intern(s, op, a, s->used, s->node[a].type, 1, 1, 1);
            break;
        case K_GOAL:
            if (!statement || n || s->node[a].type != K_BOOL) return 0;
            kind = 'g';
            val = a;
            break;
        default:
            if (statement) return 0;
            val = infer(s, op, arg[0], arg[1], arg[2], &hyp);
            if (!val || s->node[val].type != K_BOOL) return 0;
            kind = 'p';
            ++s->steps;
        }
        if (!val) return 0;
        s->slot[s->used++] = (Slot){hyp, val, kind};
    }
    return 1;
}

int k2_check(Arena *s, const uint8_t *stmt, size_t ns, const uint8_t *proof, size_t np) {
    for (unsigned i = 0; i < K_CAP; ++i) s->buckets[i] = 0;
    for (unsigned i = 0; i < 64; ++i) s->assumptions[i] = 0;
    s->count = 1;
    s->used = 3;
    s->steps = 0;
    s->fuel = 16000000;
    s->node[0] = (Node){0};
    s->slot[K_BOOL] = (Slot){0, intern(s, BOOL_NODE, 0, 0, 0, 1, 1, 1), 't'};
    s->slot[K_IND] = (Slot){0, intern(s, IND_NODE, 0, 0, 0, 1, 1, 1), 't'};
    if (!run(s, stmt, ns, 1)) return 0;
    Slot goal = s->slot[s->used - 1];
    if (goal.kind != 'g' || !run(s, proof, np, 0)) return 0;
    Slot result = s->slot[s->used - 1];
    return result.kind == 'p' && !result.assumptions && result.value == goal.value;
}
