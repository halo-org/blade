#include "mir.h"

// One dense array: a block starts with BLOCK or JOIN (its argument's id).
// BR takes the fallthrough block on true. JUMP passes a to block b.
static Ir build(const Source *s) {
    Ir ir = make_ir(1 + s->n + 3 * s->diamonds, sizeof(Expr));
    Expr *r = ir.rows;
    Id *map = alloc(s->n + 1, sizeof(Id));
    Id *stack = alloc(s->diamonds + 1, sizeof(Id));
    Id n = 1, depth = 0;
    r[n].op = BLOCK;
    for (Id i = 1; i <= s->n; ++i) {
        Expr e = rename_uses(s->ops[i], map);
        switch (e.op) {
        case IF:
            stack[depth++] = ++n;
            r[n] = (Expr){ BR, e.a, 0 };
            r[++n].op = BLOCK;
            break;
        case ELSE:
            r[stack[depth - 1]].b = n + 2;
            stack[depth - 1] = ++n;
            r[n] = (Expr){ JUMP, e.a, 0 };
            r[++n].op = BLOCK;
            break;
        case END:
            r[stack[--depth]].b = n + 2;
            ++n;
            r[n] = (Expr){ JUMP, e.a, n + 1 };
            map[i] = ++n;
            r[n].op = JOIN;
            break;
        default:
            map[i] = ++n;
            r[n] = e;
        }
    }
    CHECK(n == ir.n && !depth);
    free(stack);
    free(map);
    return ir;
}

static void optimize(Ir ir) {
    Expr *r = ir.rows;
    Gvn g = begin(ir, sizeof *r);
    Id *dom = alloc(ir.n, sizeof(Id));
    Id depth = 0;
    for (Id i = 1; i <= ir.n; ++i) {
        r[i] = rename_uses(r[i], g.rep);
        switch (r[i].op) {
        case BLOCK: case JOIN: case RET: break;
        case BR: dom[depth++] = g.top; break;
        case JUMP:
            restore(&g, dom[depth - 1]);
            if (i + 1 == r[i].b) --depth;
            break;
        default: number(&g, i, &r[i], 0);
        }
    }
    for (Id i = ir.n; i; --i) {
        switch (r[i].op) {
        case BR: case JUMP: case RET: mark(&g, r[i]); break;
        case BLOCK: case JOIN: break;
        default: sweep(&g, i, &r[i]);
        }
    }
    free(dom);
    finish(&g);
}

static Vc vcgen(Ir ir) {
    Expr *r = ir.rows;
    Vc v = proof(ir.n);
    Id *reach = alloc(ir.n + 1, sizeof(Id));
    Id path = 0;
    for (Id i = 1; i <= ir.n; ++i) {
        Expr e = r[i];
        switch (e.op) {
        case BLOCK: case JOIN: path = reach[i]; break;
        case BR:
            reach[i + 1] = symbol(&v, YES, path, v.ref[e.a], 0);
            reach[e.b] = symbol(&v, NO, path, v.ref[e.a], 0);
            break;
        case JUMP:
            if (!reach[e.b]) {
                v.ref[e.b] = v.ref[e.a];
                reach[e.b] = path;
            } else {
                v.ref[e.b] = symbol(&v, PHI, v.ref[e.b], v.ref[e.a], reach[e.b]);
                reach[e.b] = symbol(&v, REGION, reach[e.b], path, 0);
            }
            break;
        case RET: v.result = v.ref[e.a]; break;
        default: bind(&v, i, e, path);
        }
    }
    free(reach);
    return v;
}

static Code lower(Ir ir) {
    Expr *r = ir.rows;
    Code m = machine(ir.n);
    for (Id i = 1; i <= ir.n; ++i) {
        Expr e = r[i];
        switch (e.op) {
        case BLOCK: case JOIN: emit(&m, LABEL, i, 0); break;
        case BR:
            emit(&m, TEST, e.a, e.a);
            emit(&m, JZ, e.b, 0);
            break;
        case JUMP:
            emit(&m, MOV, e.b, e.a);
            if (i + 1 != e.b) emit(&m, JMP, e.b, 0);
            break;
        default: select_op(&m, i, e);
        }
    }
    return m;
}

const Design cfg = { "cfg", NULL, sizeof(Expr), build, optimize, vcgen, lower };
