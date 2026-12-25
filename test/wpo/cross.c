#include "resolver.h"
#include "wpo.h"
#include <string.h>

/* Only after proof replay can the linker lower private bodies. Field
 * references have already been resolved using the caller's public view. */
static Id callee(const World *w, const Id *base, const ModuleOp *op) {
    for (int i = 0; i < w->count; i++) {
        const Interface *m = &w->modules[i]->local;
        if (strcmp(m->name, op->module)) continue;
        int j = find_fn(m, op->name);
        if (j >= 0) return base[i] + j;
    }
    fail("missing verified callee");
}

static void lower_body(const World *w, const Id *base, Fn *f, const Body *body) {
    Id x = 1;
    for (int i = 0; i < body->count; i++) {
        const ModuleOp *op = &body->ops[i];
        if (op->op == MOD_CALL || op->op == APPLY) {
            Row call = {.op=CALL, .imm=callee(w,base,op), .hot=1, .n=1, .v={x}};
            if (op->op == APPLY) {
                call.v[1] = append(f, (Row){.op=K, .imm=op->value});
                call.n++;
            }
            x = append(f, call);
        } else {
            Id y = op->op == ADDK ? 2 : append(f, (Row){.op=K, .imm=op->value});
            x = append(f, (Row){.op=op->op == MOD_MUL ? MUL : ADD, .n=2, .v={x,y}});
        }
    }
    append(f, (Row){.op=RET, .n=1, .v={x}});
}

/* Re-derive the public affine result from SSA, independently of the
 * resolver's instruction interpreter. Low 32 bits commute with + and *.
 * All multiplications here must retain a constant operand. */
typedef struct { Affine result; int state; } Summary;
static Affine evaluate(const Program *p, Id id, Summary *memo) {
    CHECK(id && id <= p->n);
    if (memo[id].state == 2) return memo[id].result;
    CHECK(!memo[id].state);
    memo[id].state = 1;
    const Fn *f = &p->f[id];
    CHECK(f->n && f->r[f->n].op == RET);
    Affine *v = calloc(f->n+1, sizeof *v);
    CHECK(v);
    for (Id i = 1; i <= f->n; i++) {
        Row t = f->r[i];
        CHECK(t.n <= 2);
        Id x = t.n ? t.v[0] : 0, y = t.n > 1 ? t.v[1] : 0;
        CHECK(x < i && y < i && (!t.n || x) && (t.n < 2 || y));
        Affine a = v[x], b = v[y], op;
        switch (t.op) {
        case K: v[i].c = t.imm; continue;
        case ARG:
            CHECK(t.imm < f->argc && t.imm < 2);
            v[i] = (Affine){t.imm == 0, t.imm == 1, 0};
            continue;
        case RET: v[i] = a; continue;
        case CALL:
            CHECK(t.imm && t.imm <= p->n && t.n == p->f[t.imm].argc);
            op = evaluate(p, t.imm, memo);
            break;
        case ADD: op = (Affine){1,1,0}; break;
        case MUL:
            CHECK(!b.x && !b.k);
            op = (Affine){b.c,0,0};
            break;
        default: fail("unexpected affine MIR opcode");
        }
        v[i] = (Affine){op.x*a.x + op.k*b.x, op.x*a.k + op.k*b.k,
                        op.x*a.c + op.k*b.c + op.c};
    }
    memo[id].result = v[f->n];
    memo[id].state = 2;
    free(v);
    return memo[id].result;
}

static void check_contract(const Program *p, Id root, Affine post) {
    Summary *memo = calloc(p->n+1, sizeof *memo);
    CHECK(memo);
    Affine actual = evaluate(p, root, memo);
    CHECK(actual.x == post.x && actual.k == post.k && actual.c == post.c);
    free(memo);
}

void check_wpo(const World *w, const char *root) {
    const Module *entry = lookup(w, root);
    int exported = find_fn(&entry->api, "run");
    if (exported < 0 || entry->api.fns[exported].generic) fail("need exported unary run");
    Affine post = entry->api.fns[exported].post;
    Id base[MODULES], start = 0;
    Program p = {0};
    for (int i = 0; i < w->count; i++) {
        const Module *m = w->modules[i];
        if (!m->certificate) fail("missing proof for %s", m->api.name);
        base[i] = p.n+1;
        for (int j = 0; j < m->local.nfns; j++) {
            const Signature *sig = &m->local.fns[j];
            bool live = m == entry && !strcmp(sig->name, "run");
            Id id = add_fn(&p, 1+sig->generic, false, live);
            if (live) start = id;
        }
    }
    for (int i = 0; i < w->count; i++) {
        const Module *m = w->modules[i];
        for (int j = 0; j < m->local.nfns; j++)
            lower_body(w, base, &p.f[base[i]+j], m->body[j]);
    }
    check_contract(&p, start, post);
    Stats stats = optimize(&p, (Policy){12,30,50,150});
    check_contract(&p, start, post);
    printf("cross_rows=%u->%u cross_sites=%u\n", stats.before, stats.after, stats.sites);
    release(&p);
}
