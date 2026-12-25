#include "mir.h"

// Inputs are in topological order. Pure data nodes float; potentially
// trapping operations and phis have explicit control dependencies.
typedef struct { Expr e; Id ctrl; } Node;
_Static_assert(sizeof(Node) == sizeof(Expr) + sizeof(Id), "packed node");
typedef struct { Id branch, yes, value; } Split;

static Ir build(const Source *s) {
    Ir ir = make_ir(1 + s->n + 2 * s->diamonds, sizeof(Node));
    Node *r = ir.rows;
    Id *map = alloc(s->n + 1, sizeof(Id));
    Split *stack = alloc(s->diamonds + 1, sizeof(Split));
    Id n = 1, ctrl = 1, depth = 0;
    r[1].e.op = START;
    for (Id i = 1; i <= s->n; ++i) {
        Expr e = rename_uses(s->ops[i], map);
        switch (e.op) {
        case IF:
            r[++n] = (Node){ e, ctrl };
            stack[depth++].branch = n;
            ctrl = ++n;
            r[n] = (Node){ { YES, 0, 0 }, n - 1 };
            break;
        case ELSE:
            stack[depth - 1].yes = ctrl;
            stack[depth - 1].value = e.a;
            ctrl = ++n;
            r[n] = (Node){ { NO, 0, 0 }, stack[depth - 1].branch };
            break;
        case END: {
            Split t = stack[--depth];
            r[++n].e = (Expr){ REGION, t.yes, ctrl };
            ctrl = n;
            map[i] = ++n;
            r[n] = (Node){ { PHI, t.value, e.a }, ctrl };
            break;
        }
        default:
            map[i] = ++n;
            r[n] = (Node){ e, checked(e.op) || e.op == RET ? ctrl : 0 };
        }
    }
    CHECK(n == ir.n && !depth);
    free(stack);
    free(map);
    return ir;
}

static void optimize(Ir ir) {
    Node *r = ir.rows;
    Gvn g = begin(ir, sizeof *r);
    for (Id i = 1; i <= ir.n; ++i) {
        Expr *e = &r[i].e;
        *e = rename_uses(*e, g.rep);
        switch (e->op) {
        case START: case IF: case YES: case NO: case REGION: case PHI: case RET: break;
        default: number(&g, i, e, r[i].ctrl);
        }
    }
    for (Id i = ir.n; i; --i) {
        Expr *e = &r[i].e;
        switch (e->op) {
        case START: case YES: case NO: case REGION: break;
        case IF: case PHI: case RET: mark(&g, *e); break;
        default: sweep(&g, i, e);
        }
    }
    finish(&g);
}

static Vc vcgen(Ir ir) {
    Node *r = ir.rows;
    Vc v = proof(ir.n);
    for (Id i = 1; i <= ir.n; ++i) {
        Expr e = r[i].e;
        Id c = r[i].ctrl;
        switch (e.op) {
        case START: case IF: break;
        case YES: case NO:
            v.ref[i] = symbol(&v, e.op, v.ref[r[c].ctrl], v.ref[r[c].e.a], 0);
            break;
        case REGION: v.ref[i] = symbol(&v, REGION, v.ref[e.a], v.ref[e.b], 0); break;
        case PHI: v.ref[i] = symbol(&v, PHI, v.ref[e.a], v.ref[e.b], v.ref[r[c].e.a]); break;
        case RET: v.result = v.ref[e.a]; break;
        default: bind(&v, i, e, v.ref[c]);
        }
    }
    return v;
}

typedef struct {
    Id first, last, term, yes, no, into, value;
} Block;

// Reconstruct basic blocks and schedule data as early as its inputs allow.
// Input blocks of a non-phi are dominance-comparable; the larger topological
// number is deeper. Checked operations stay at their control dependencies.
static Code lower(Ir ir) {
    Node *r = ir.rows;
    Code m = machine(ir.n);
    Block *blocks = alloc(ir.n + 1, sizeof(Block));
    Id *home = alloc(ir.n + 1, sizeof(Id));
    Id *next = alloc(ir.n + 1, sizeof(Id));
    for (Id i = 1; i <= ir.n; ++i) {
        Expr e = r[i].e;
        Id c = r[i].ctrl;
        switch (e.op) {
        case START: case DEAD: break;
        case IF: case RET: blocks[c].term = i; break;
        case YES: blocks[r[c].ctrl].yes = i; break;
        case NO: blocks[r[c].ctrl].no = i; break;
        case REGION: blocks[e.a].term = blocks[e.b].term = i; break;
        case PHI: {
            Block *a = &blocks[r[c].e.a], *b = &blocks[r[c].e.b];
            a->into = b->into = i;
            a->value = e.a;
            b->value = e.b;
            home[i] = c;
            break;
        }
        default: {
            if (!c) {
                c = 1;
                if (arity(e.op)) {
                    c = home[e.a];
                    if (home[e.b] > c) c = home[e.b];
                }
            }
            home[i] = c;
            Block *b = &blocks[c];
            if (b->last) next[b->last] = i;
            else b->first = i;
            b->last = i;
        }
        }
    }
    for (Id i = 1; i <= ir.n; ++i) {
        Block b = blocks[i];
        if (!b.term) continue;
        emit(&m, LABEL, i, 0);
        for (Id j = b.first; j; j = next[j]) select_op(&m, j, r[j].e);
        Expr t = r[b.term].e;
        switch (t.op) {
        case IF:
            emit(&m, TEST, t.a, t.a);
            emit(&m, JZ, b.no, 0);
            emit(&m, JMP, b.yes, 0);
            break;
        case REGION:
            emit(&m, MOV, b.into, b.value);
            emit(&m, JMP, b.term, 0);
            break;
        case RET: select_op(&m, b.term, t); break;
        default: abort();
        }
    }
    free(next);
    free(home);
    free(blocks);
    return m;
}

const Design sea = { "sea", "ctrl", sizeof(Node), build, optimize, vcgen, lower };
