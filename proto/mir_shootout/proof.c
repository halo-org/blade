#include "mir.h"

Vc proof(Id n) {
    return (Vc){ .ref = alloc(n + 1, sizeof(Id)), .cap = 3 * n + 1,
                 .terms = alloc(3 * n + 1, sizeof(Symbol)),
                 .checks = alloc(n, sizeof(Check)) };
}

Id symbol(Vc *v, Op op, Id a, Id b, Id selector) {
    CHECK(v->len + 1 < v->cap);
    v->terms[++v->len] = (Symbol){ { op, a, b }, selector };
    return v->len;
}

void bind(Vc *v, Id id, Expr e, Id path) {
    if (e.op == DEAD) return;
    e = rename_uses(e, v->ref);
    if (checked(e.op)) v->checks[v->count++] = (Check){ e.op, path, e.a, e.b };
    v->ref[id] = symbol(v, e.op, e.a, e.b, 0);
}

void dump_vc(const Vc *v) {
    puts("s0 = true");
    for (Id i = 1; i <= v->len; ++i) {
        Symbol t = v->terms[i];
        Expr e = t.e;
        printf("s%u = ", i);
        switch (e.op) {
        case X: case Y: printf("%s", name(e.op)); break;
        case LIT: printf("%u", e.a); break;
        case YES: case NO: printf("s%u && %ss%u", e.a, e.op == NO ? "!" : "", e.b); break;
        case REGION: printf("s%u || s%u", e.a, e.b); break;
        case PHI: printf("s%u ? s%u : s%u", t.selector, e.a, e.b); break;
        case LOAD: printf("table[s%u]", e.a); break;
        default: printf("%s s%u s%u", name(e.op), e.a, e.b); break;
        }
        putchar('\n');
    }
    for (Id i = 0; i < v->count; ++i) {
        Check c = v->checks[i];
        printf("s%u => ", c.path);
        if (c.kind == ADD) printf("s%u <= UINT32_MAX - s%u\n", c.a, c.b);
        else printf("s%u < len\n", c.a);
    }
    printf("result s%u\n", v->result);
}

Result evaluate(const Vc *v, Input in) {
    uint32_t *s = alloc(v->len + 1, sizeof *s);
    s[0] = 1;
    for (Id i = 1; i <= v->len; ++i) {
        Symbol t = v->terms[i];
        Expr e = t.e;
        CHECK((e.op == LIT || e.a < i) && e.b < i && t.selector < i);
        uint32_t a = e.op == LIT ? e.a : s[e.a], b = s[e.b];
        switch (e.op) {
        case X: s[i] = in.x; break;
        case Y: s[i] = in.y; break;
        case LIT: s[i] = a; break;
        case XOR: s[i] = a ^ b; break;
        case AND: s[i] = a & b; break;
        case ADD: s[i] = a + b; break;
        // Give reads a total interpretation. Only an active path needs a proof.
        case LOAD: s[i] = a < in.len ? in.table[a] : 0; break;
        case YES: s[i] = a && b; break;
        case NO: s[i] = a && !b; break;
        case REGION: s[i] = a || b; break;
        case PHI: s[i] = s[t.selector] ? a : b; break;
        default: abort();
        }
    }
    CHECK(v->result && v->result <= v->len);
    Result r = {true, s[v->result]};
    for (Id i = 0; i < v->count; ++i) {
        Check c = v->checks[i];
        if (s[c.path] && !(c.kind == ADD ? s[c.a] <= UINT32_MAX - s[c.b]
                                         : s[c.a] < in.len)) r.ok = false;
    }
    free(s);
    return r;
}

void free_vc(Vc *v) {
    free(v->ref);
    free(v->terms);
    free(v->checks);
}
