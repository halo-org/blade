#include "mir.h"

// let i = rhs in next. The RHS of a conditional is IF pred (i+1) b;
// each arm is a lexical chain ending in YIELD. No explicit phi or jumps.
typedef struct { Expr rhs; Id next; } Let;
_Static_assert(sizeof(Let) == sizeof(Expr) + sizeof(Id), "packed let");

static Ir build(const Source *s) {
    Ir ir = make_ir(s->n, sizeof(Let));
    Let *r = ir.rows;
    Id *map = alloc(s->n + 1, sizeof(Id));
    Id *stack = alloc(s->diamonds + 1, sizeof(Id));
    Id depth = 0;
    for (Id i = 1; i <= s->n; ++i) {
        Expr e = rename_uses(s->ops[i], map);
        map[i] = i;
        switch (e.op) {
        case IF:
            stack[depth++] = i;
            r[i].rhs = e;
            break;
        case ELSE:
            r[stack[depth - 1]].rhs.b = i + 1;
            r[i].rhs = (Expr){ YIELD, e.a, 0 };
            break;
        case END:
            map[i] = stack[--depth];
            r[map[i]].next = i + 1;
            r[i].rhs = (Expr){ YIELD, e.a, 0 };
            break;
        case RET: r[i].rhs = e; break;
        default: r[i] = (Let){ e, i + 1 };
        }
    }
    CHECK(!depth);
    free(stack);
    free(map);
    return ir;
}

static void visit(Let *r, Gvn *g, Id i) {
    bool root = i == 1;
    Id snapshot = g->top;
    for (; i; i = r[i].next) {
        Expr *e = &r[i].rhs;
        *e = rename_uses(*e, g->rep);
        if (e->op == IF) {
            visit(r, g, i + 1);
            visit(r, g, e->b);
        } else if (e->op != YIELD && e->op != RET) number(g, i, e, 0);
    }
    if (!root) restore(g, snapshot);
}

static void optimize(Ir ir) {
    Let *r = ir.rows;
    Gvn g = begin(ir, sizeof *r);
    visit(r, &g, 1);
    for (Id i = ir.n; i; --i) {
        Expr *e = &r[i].rhs;
        if (e->op == IF || e->op == YIELD || e->op == RET) mark(&g, *e);
        else sweep(&g, i, e);
    }
    finish(&g);
}

static Id vc_term(const Let *r, Vc *v, Id i, Id path) {
    for (; i; i = r[i].next) {
        Expr e = r[i].rhs;
        if (e.op == RET || e.op == YIELD) return v->ref[e.a];
        if (e.op == IF) {
            Id cond = v->ref[e.a];
            Id a = vc_term(r, v, i + 1, symbol(v, YES, path, cond, 0));
            Id b = vc_term(r, v, e.b, symbol(v, NO, path, cond, 0));
            v->ref[i] = symbol(v, PHI, a, b, cond);
        } else bind(v, i, e, path);
    }
    abort();
}

static Vc vcgen(Ir ir) {
    Vc v = proof(ir.n);
    v.result = vc_term(ir.rows, &v, 1, 0);
    return v;
}

static void lower_term(const Let *r, Code *m, Id i, Id into) {
    for (; i; i = r[i].next) {
        Expr e = r[i].rhs;
        if (e.op == IF) {
            emit(m, TEST, e.a, e.a);
            emit(m, JZ, e.b, 0);
            lower_term(r, m, i + 1, i);
            emit(m, JMP, r[i].next, 0);
            emit(m, LABEL, e.b, 0);
            lower_term(r, m, e.b, i);
            emit(m, LABEL, r[i].next, 0);
        } else if (e.op == YIELD) emit(m, MOV, into, e.a);
        else select_op(m, i, e);
    }
}

static Code lower(Ir ir) {
    Code m = machine(ir.n);
    lower_term(ir.rows, &m, 1, 0);
    return m;
}

const Design anf = { "anf", "next", sizeof(Let), build, optimize, vcgen, lower };
