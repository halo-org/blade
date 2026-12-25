#include "vcgen.h"
#include <string.h>

/* Every arithmetic input is an i32. Even INT_MIN * 2^31 fits in int64_t;
 * never depend on C overflow or a right shift of a negative number. */
static int64_t eval(Op op, int64_t a, int64_t b) {
    switch (op) {
    case ADD: return a + b;
    case SUB: return a - b;
    case MUL: return a * b;
    case DIV: return a / b;
    case REM: return a % b;
    case SHL: return a * (INT64_C(1) << b);
    case SHR: return a < 0 ? -1 - ((-1 - a) >> b) : a >> b;
    case EQ: return a == b;
    case NE: return a != b;
    case LT: return a < b;
    case GE: return a >= b;
    case LE: return a <= b;
    case GT: return a > b;
    default: return 0; /* non-binary terms handled by callers */
    }
}

static int32_t load(Input v, int32_t i) { return i % 2 ? v.odd : v.even; }

static int64_t get(const int32_t *env, Ref a) {
    return a.reg == LITERAL ? a.imm : env[a.reg];
}

static bool check(const int32_t *env, const Pred *ps, Kind kind, Witness *w) {
    for (int i = 0; i < CLAUSES && ps[i].rel; i++) {
        int64_t a = get(env, ps[i].a), b = get(env, ps[i].b) + ps[i].offset;
        if (!eval(ps[i].rel, a, b)) {
            w->site.kind = kind;
            w->site.clause = i;
            w->lhs = a;
            w->rhs = b;
            return false;
        }
    }
    return true;
}

static Outcome fail(Witness *w, Kind kind, int64_t a, int64_t b) {
    w->site.kind = kind;
    w->lhs = a;
    w->rhs = b;
    return VIOLATION;
}

/* Execute MIR, not an abstract countermodel. In particular, a failed
 * inductive step from an unreachable header state is not a concrete bug. */
Outcome replay(const Function *f, Input in, unsigned fuel, Witness *w) {
    int32_t reg[LOCAL + INSTS] = {[X] = in.x, [N] = in.n};
    int current = 0, cut = 0;
    int64_t rank = 0;
    *w = (Witness){.input = in};
    if (in.n < 0 || !check(reg, f->requires, INIT, w)) return EXCLUDED;
    while (fuel--) {
        const Block *b = &f->block[current];
        w->site = (Site){.block = current};
        if (b->invariant[0].rel) {
            cut = current;
            w->p = reg[P];
            w->q = reg[Q];
            rank = get(reg, b->high) - get(reg, b->low);
            if (rank < 0) return fail(w, NONNEG, rank, 0);
        }
        for (int i = 0; i < INSTS && b->code[i].op; i++) {
            Inst s = b->code[i];
            int64_t a = get(reg, s.a), v;
            if (s.op == LOAD) {
                if (a < 0 || a >= in.n) return fail(w, INDEX, a, in.n);
                v = load(in, a);
            } else {
                int64_t c = get(reg, s.b);
                if (s.op == SLICE) {
                    if (a < 0 || a > c || c > in.n) return fail(w, WINDOW, a, c);
                    v = c - a;
                } else {
                    if (s.op == DIV || s.op == REM) {
                        if (!c) return fail(w, NONZERO, a, c);
                        if (a == INT32_MIN && c == -1) return fail(w, RANGE, a, c);
                    }
                    if ((s.op == SHL || s.op == SHR) && (c < 0 || c >= 32))
                        return fail(w, SHIFT, a, c);
                    v = eval(s.op, a, c);
                    if (v < INT32_MIN || v > INT32_MAX) return fail(w, RANGE, a, c);
                }
            }
            reg[LOCAL + i] = (int32_t)v;
            w->site.pc++;
        }
        Pred test = b->branch;
        bool take = !test.rel || eval(test.rel, get(reg, test.a),
                                     get(reg, test.b) + test.offset);
        Edge e = take ? b->yes : b->no;
        int32_t p = get(reg, e.p);
        if (e.to == RET) {
            reg[RESULT] = p;
            return check(reg, f->ensures, POST, w) ? RETURNED : VIOLATION;
        }
        reg[Q] = get(reg, e.q);
        reg[P] = p;
        current = e.to;
        const Block *dest = &f->block[current];
        if (dest->invariant[0].rel) {
            bool back = current == cut;
            if (!check(reg, dest->invariant, back ? PRESERVE : INIT, w)) return VIOLATION;
            int64_t next = get(reg, dest->high) - get(reg, dest->low);
            if (back && next >= rank) return fail(w, DECREASE, next, rank);
        }
    }
    return FUEL;
}

typedef struct {
    int32_t var[Q + 1];
    bool known[TERMS];
    int64_t value[TERMS];
    const Plan *plan;
    Input input;
} Model;

static int64_t term(Model *m, Id id) {
    if (m->known[id]) return m->value[id];
    Term t = m->plan->term[id];
    int64_t v;
    switch (t.op) {
    case CONST: v = t.a; break;
    case VAR: v = m->var[t.a]; break;
    case AND: v = term(m, t.a) && term(m, t.b); break;
    case LOAD: v = load(m->input, term(m, t.a)); break;
    default: v = eval(t.op, term(m, t.a), term(m, t.b)); break;
    }
    m->known[id] = true;
    return m->value[id] = v;
}

/* Check correspondence between the independently executed trace and the
 * generated implication, including polarity on branches and phi bindings. */
int refute(const Plan *p, Input in, int32_t phi, int32_t q, const Site *filter) {
    Model m;
    memset(m.known, 0, p->terms * sizeof(bool));
    m.plan = p;
    m.input = in;
    m.var[X] = in.x;
    m.var[N] = in.n;
    m.var[P] = phi;
    m.var[Q] = q;
    for (int i = 0; i < p->count; i++) {
        VC v = p->vc[i];
        Site a = v.site;
        if (filter && (a.kind != filter->kind || a.block != filter->block ||
                       a.pc != filter->pc || a.clause != filter->clause)) continue;
        if (term(&m, v.path) && !term(&m, v.goal)) return i;
    }
    return -1;
}
