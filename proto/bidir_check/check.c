#include "check.h"
#include <stdbool.h>

#define TRY(call) do { Error err_ = (call); if (err_) return err_; } while (0)

static bool integer(Kind k) { return k >= U8 && k <= I64; }
static bool affine(Kind k) { return k == STRUCT || k == SLICE; }

Type full(Kind k) {
    if (!integer(k)) return (Type){0};
    unsigned bits = 8u << ((k - U8) % 4);
    Int span = (Int)1 << bits;
    Int lo = k >= I8 ? -span / 2 : 0;
    return (Type){k, 0, lo, lo + span - 1};
}

static bool same(Type x, Type y) { return x.kind == y.kind && x.id == y.id; }
static Error fits(Type got, Type want) {
    if (want.kind == INFER) return OK;
    if (!same(got, want)) return MISMATCH;
    return got.lo < want.lo || got.hi > want.hi ? BOUND : OK;
}

static bool valid(const Module *m, Type t) {
    if (t.lo > t.hi) return false;
    if (integer(t.kind)) return fits(t, full(t.kind)) == OK;
    if (t.kind == SLICE)
        return integer(t.id) && t.lo >= 0 && t.hi <= UINT64_MAX;
    if (t.lo || t.hi) return false;
    if (t.kind == STRUCT || t.kind == ENUM)
        return t.id < m->types && m->decl[t.id].kind == t.kind;
    return t.kind == CAP && t.id && !(t.id & (t.id - 1)) && !(t.id & ~EFFECTS);
}

static Error declarations(const Module *m) {
    for (size_t i = 0; i < m->types; i++) {
        const Decl *d = &m->decl[i];
        if (d->kind == ENUM) {
            if (!d->count || d->count > VARIANTS) return BAD_DECL;
        } else {
            if (d->kind != STRUCT || d->count > FIELDS) return BAD_DECL;
            for (unsigned j = 0; j < d->count; j++) {
                Type t = d->field[j];
                if ((!integer(t.kind) && t.kind != ENUM) || !valid(m, t)) return BAD_DECL;
            }
        }
    }
    return OK;
}

static Error signature(const Module *m, const Signature *s) {
    if (!valid(m, s->result) || s->result.kind == CAP || s->arity > PARAMS ||
        !s->work || !(s->effects & DECLARED)) return SIGNATURE;
    unsigned available = DECLARED;
    for (unsigned i = 0; i < s->arity; i++) {
        Param p = s->param[i];
        if (!valid(m, p.type)) return SIGNATURE;
        if (p.mode != VALUE && ((p.mode != SHARED && p.mode != UNIQUE) ||
                                 !affine(p.type.kind))) return SIGNATURE;
        if (p.type.kind == CAP) available |= p.type.id;
    }
    return (s->effects & ~available) ? CAPABILITY : OK;
}

typedef struct {
    Type type;
    Mode mode;
    unsigned owner, shared;
    bool moved, exclusive, busy;
} Binding;

typedef struct {
    const Module *module;
    const Function *fn;
    Report *report;
    uint64_t spent;
    size_t cursor;
    unsigned locals, arms;
    Binding slot[LOCALS];
} Checker;

static Error charge(Checker *c, uint64_t n) {
    if (n > c->fn->sig.work - c->spent) return WORK;
    c->spent += n;
    return OK;
}

/* The cursor never rewinds. A failed synthesis never retries in check mode. */
static Error next(Checker *c, const Node **n) {
    c->report->node = c->cursor;
    if (c->cursor == c->fn->nodes) return SYNTAX;
    TRY(charge(c, 1));
    *n = &c->fn->ast[c->cursor++];
    c->report->visited++;
    return OK;
}

static Error bind(Checker *c, Binding b) {
    if (c->locals == LOCALS) return LIMIT;
    c->slot[c->locals++] = b;
    return OK;
}

static Error lookup(Checker *c, unsigned id, Binding **out) {
    if (id >= c->locals) return UNKNOWN;
    Binding *b = &c->slot[id];
    if (b->moved) return MOVED;
    if (b->exclusive || b->busy) return ALIAS;
    *out = b;
    return OK;
}

static Error arithmetic(Op op, Type a, Type b, Type *out) {
    Type result = full(a.kind);
    if (op == ADD) {
        result.lo = a.lo + b.lo;
        result.hi = a.hi + b.hi;
    } else if (op == SUB) {
        result.lo = a.lo - b.hi;
        result.hi = a.hi - b.lo;
    } else {
        /* Products of two u64 endpoints need not fit signed Int. */
        Int x[] = {a.lo, a.hi}, y[] = {b.lo, b.hi};
        for (int i = 0; i < 4; i++) {
            Int p;
            if (__builtin_mul_overflow(x[i/2], y[i%2], &p)) return BOUND;
            if (!i || p < result.lo) result.lo = p;
            if (!i || p > result.hi) result.hi = p;
        }
    }
    TRY(fits(result, full(a.kind)));
    *out = result;
    return OK;
}

static Error expr(Checker *, unsigned, Type, Type *);

static Error index_of(Checker *c, unsigned depth, Type slice) {
    if (slice.kind != SLICE) return MISMATCH;
    Type idx;
    TRY(expr(c, depth, full(U64), &idx));
    return idx.hi < slice.lo ? OK : BOUND;
}

static Error call(Checker *c, const Node *n, unsigned depth, Type *out) {
    if (n->a >= c->module->count) return UNKNOWN;
    const Signature *s = &c->module->fn[n->a].sig;
    if (n->b != s->arity) return ARITY;
    if (s->effects & ~c->fn->sig.effects) return EFFECT;
    TRY(charge(c, s->work));
    Binding *held[PARAMS];
    unsigned count = 0;
    for (unsigned i = 0; i < s->arity; i++) {
        Param p = s->param[i];
        if (p.type.kind == CAP || p.mode != VALUE) {
            const Node *arg;
            TRY(next(c, &arg));
            if (arg->op != PASS) return CAPABILITY;
            Binding *b;
            TRY(lookup(c, arg->a, &b));
            if (p.type.kind == CAP && !same(b->type, p.type)) return CAPABILITY;
            if (b->mode != p.mode) return ALIAS;
            TRY(fits(b->type, p.type));
            if (b->mode == UNIQUE) {
                /* Reject reuse, even inside another argument's nested call. */
                b->busy = true;
                held[count++] = b;
            }
        } else {
            Type arg;
            TRY(expr(c, depth, p.type, &arg));
        }
    }
    while (count) held[--count]->busy = false;
    *out = s->result;
    return OK;
}

/* No consuming moves inside arms. This makes the ownership state identical
 * at the join without copying or scanning the environment for each arm. */
static Error match(Checker *c, const Node *n, unsigned depth, Type want, Type *out) {
    Type tag;
    TRY(expr(c, depth, (Type){0}, &tag));
    if (tag.kind != ENUM) return MISMATCH;
    unsigned count = c->module->decl[tag.id].count;
    if (n->a != count) return PATTERN;
    uint32_t seen = 0;
    uint64_t base = c->spent, peak = base;
    c->arms++;
    for (unsigned i = 0; i < count; i++) {
        c->spent = base;
        const Node *arm;
        TRY(next(c, &arm));
        if (arm->op != ARM || arm->a >= count) return PATTERN;
        uint32_t bit = UINT32_C(1) << arm->a;
        if (seen & bit) return PATTERN;
        seen |= bit;
        Type value;
        TRY(expr(c, depth, want, &value));
        if (!i) {
            *out = value;
            if (want.kind == INFER) {
                want = integer(value.kind) ? full(value.kind) : value;
                if (want.kind == SLICE) { want.lo = 0; want.hi = UINT64_MAX; }
            }
        } else {
            if (value.lo < out->lo) out->lo = value.lo;
            if (value.hi > out->hi) out->hi = value.hi;
        }
        if (c->spent > peak) peak = c->spent;
    }
    c->arms--;
    c->spent = peak;
    return OK;
}

/* INFER synthesizes; otherwise propagate an expected type downward, then
 * check the synthesized refinement upward. Keep the tighter interval. */
static Error expr(Checker *c, unsigned depth, Type want, Type *out) {
    if (depth > DEPTH) return LIMIT;
    const Node *n;
    TRY(next(c, &n));
    Binding *b;
    Type t = {0};
    switch (n->op) {
    case LIT: {
        Kind k = n->a ? n->a : want.kind;
        if (!k) return AMBIGUOUS;
        if (!integer(k)) return MISMATCH;
        t = (Type){k, 0, n->number, n->number};
        TRY(fits(t, full(k)));
        break;
    }
    case GET:
    case MOVE:
        TRY(lookup(c, n->a, &b));
        t = b->type;
        if (t.kind == CAP) return CAPABILITY;
        if (n->op == MOVE) {
            if (!affine(t.kind)) return MISMATCH;
            if (c->arms || b->mode != VALUE || b->shared) return ALIAS;
            b->moved = true;
        } else if (affine(t.kind)) return NEED_MOVE;
        break;
    case FIELD:
        TRY(lookup(c, n->a, &b));
        if (b->type.kind != STRUCT) return MISMATCH;
        const Decl *record = &c->module->decl[b->type.id];
        if (n->b >= record->count) return UNKNOWN;
        t = record->field[n->b];
        break;
    case LENGTH:
    case AT:
        TRY(lookup(c, n->a, &b));
        if (b->type.kind != SLICE) return MISMATCH;
        if (n->op == LENGTH) t = (Type){U64, 0, b->type.lo, b->type.hi};
        else {
            /* The index may contain calls, but cannot consume this slice. */
            TRY(index_of(c, depth + 1, b->type));
            TRY(lookup(c, n->a, &b));
            t = full(b->type.id);
        }
        break;
    case ADD:
    case SUB:
    case MUL: {
        Type left, right;
        if (want.kind && !integer(want.kind)) return MISMATCH;
        TRY(expr(c, depth + 1, full(want.kind), &left));
        if (!integer(left.kind)) return MISMATCH;
        TRY(expr(c, depth + 1, full(left.kind), &right));
        TRY(arithmetic(n->op, left, right, &t));
        break;
    }
    case PACK:
    case TAG: {
        if (!want.kind) return AMBIGUOUS;
        if (want.kind != (n->op == PACK ? STRUCT : ENUM)) return MISMATCH;
        const Decl *d = &c->module->decl[want.id];
        if (n->op == TAG) {
            if (n->a >= d->count) return PATTERN;
        } else {
            if (n->a != d->count) return ARITY;
            for (unsigned i = 0; i < d->count; i++) {
                Type field;
                TRY(expr(c, depth + 1, d->field[i], &field));
            }
        }
        t = want;
        break;
    }
    case CALL: TRY(call(c, n, depth + 1, &t)); break;
    case MATCH: TRY(match(c, n, depth + 1, want, &t)); break;
    case READ_CLOCK:
    case RANDOM_BYTE: {
        unsigned bit = n->op == READ_CLOCK ? CLOCK : RNG;
        if (!(c->fn->sig.effects & bit)) return EFFECT;
        TRY(lookup(c, n->a, &b));
        if (b->type.kind != CAP || b->type.id != bit) return CAPABILITY;
        t = full(bit == CLOCK ? U64 : U8);
        break;
    }
    default: return SYNTAX;
    }
    TRY(fits(t, want));
    *out = t;
    return OK;
}

static Error body(Checker *c) {
    const Signature *s = &c->fn->sig;
    if (!c->fn->ast) return SYNTAX;
    c->cursor = c->spent = c->locals = c->arms = 0;
    c->report->lines++;
    for (unsigned i = 0; i < s->arity; i++) {
        Param p = s->param[i];
        TRY(bind(c, (Binding){.type=p.type, .mode=p.mode}));
    }
    for (;;) {
        const Node *n;
        TRY(next(c, &n));
        c->report->lines++;
        Binding *b;
        Type t;
        switch (n->op) {
        case LET:
            if (n->annotation.kind && !valid(c->module, n->annotation)) return MISMATCH;
            TRY(expr(c, 1, n->annotation, &t));
            TRY(bind(c, (Binding){.type=t}));
            break;
        case BORROW:
        case BORROW_MUT:
            TRY(lookup(c, n->a, &b));
            if (!affine(b->type.kind) || b->mode != VALUE) return ALIAS;
            if (n->op == BORROW_MUT) {
                if (b->shared) return ALIAS;
                b->exclusive = true;
            } else b->shared++;
            TRY(bind(c, (Binding){.type=b->type, .owner=n->a,
                                  .mode=n->op == BORROW_MUT ? UNIQUE : SHARED}));
            break;
        case END_LOAN: {
            TRY(lookup(c, n->a, &b));
            if (b->mode == VALUE || n->a < s->arity) return ALIAS;
            Binding *owner = &c->slot[b->owner];
            if (b->mode == UNIQUE) owner->exclusive = false;
            else owner->shared--;
            b->moved = true;
            break;
        }
        case STORE:
            TRY(lookup(c, n->a, &b));
            if (b->mode != UNIQUE) return ALIAS;
            TRY(index_of(c, 1, b->type));
            TRY(expr(c, 1, full(b->type.id), &t));
            break;
        case RETURN:
            TRY(expr(c, 1, s->result, &t));
            return c->cursor == c->fn->nodes ? OK : SYNTAX;
        default: return SYNTAX;
        }
    }
}

/* Only signature lookup crosses a function boundary. Calls never trigger
 * inference or a visit to another body, including forward/recursive calls. */
Report check_module(const Module *m) {
    Report r = {0};
    if (!m || (m->types && !m->decl) || (m->count && !m->fn))
        return (Report){.error=BAD_DECL};
    r.error = declarations(m);
    if (r.error) return r;
    for (size_t i = 0; i < m->count; i++) {
        r.function = i;
        r.error = signature(m, &m->fn[i].sig);
        if (r.error) return r;
    }
    Checker c;
    c.module = m;
    c.report = &r;
    for (size_t i = 0; i < m->count; i++) {
        r.function = i;
        c.fn = &m->fn[i];
        r.error = body(&c);
        if (r.error) return r;
    }
    return r;
}
