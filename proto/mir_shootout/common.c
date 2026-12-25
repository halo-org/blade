#include "mir.h"
#include <string.h>

void *alloc(size_t n, size_t width) {
    void *p = calloc(n, width);
    CHECK(p);
    return p;
}

Ir make_ir(Id n, size_t width) {
    return (Ir){ n, alloc(n + 1, width) };
}

const char *name(Op op) {
    static const char *const names[OPS] = {
        "dead", "x", "y", "lit", "xor", "and", "add", "load",
        "if", "else", "end", "ret", "block", "br", "jump", "join", "yield",
        "start", "yes", "no", "region", "phi"
    };
    CHECK(op < OPS);
    return names[op];
}

// Lossless text format for the three arenas. Use memcpy rather than aliasing
// a binding or node with an unrelated struct type.
void dump_ir(FILE *out, const Design *d, Ir ir) {
    fprintf(out, "%s %u\n", d->name, ir.n);
    for (Id i = 1; i <= ir.n; ++i) {
        const char *row = (const char *)ir.rows + i * d->width;
        Expr e;
        memcpy(&e, row, sizeof e);
        fprintf(out, "%u %-7s %u %u", i, name(e.op), e.a, e.b);
        if (d->extra) {
            Id edge;
            memcpy(&edge, row + sizeof e, sizeof edge);
            fprintf(out, " %s=%u", d->extra, edge);
        }
        fputc('\n', out);
    }
    CHECK(!ferror(out));
}

Ir read_ir(FILE *in, const Design *d) {
    char tag[16];
    Id count;
    CHECK(fscanf(in, "%15s %u", tag, &count) == 2 && !strcmp(tag, d->name));
    CHECK(count && count < UINT32_MAX);
    Ir ir = make_ir(count, d->width);
    for (Id i = 1; i <= count; ++i) {
        char *row = (char *)ir.rows + i * d->width;
        Id id;
        Expr e = {0};
        CHECK(fscanf(in, "%u %15s %u %u", &id, tag, &e.a, &e.b) == 4 && id == i);
        while (e.op < OPS && strcmp(tag, name(e.op))) ++e.op;
        CHECK(e.op < OPS);
        memcpy(row, &e, sizeof e);
        if (d->extra) {
            Id edge;
            CHECK(fscanf(in, " %15[^=]=%u", tag, &edge) == 2 && !strcmp(tag, d->extra));
            memcpy(row + sizeof e, &edge, sizeof edge);
        }
    }
    CHECK(fscanf(in, " %15s", tag) == EOF && !ferror(in));
    return ir;
}

Gvn begin(Ir ir, size_t width) {
    Id n = ir.n;
    Id cap = 1;
    while (cap < n) cap *= 2;
    Gvn g = {
        .rows = ir.rows, .width = width,
        .rep = alloc(n + 1, sizeof(Id)), .buckets = alloc(cap, sizeof(Id)),
        .trail = alloc(n, sizeof(Id)), .mask = cap - 1,
        .entries = alloc(n + 1, sizeof(Entry)), .live = alloc(n + 1, sizeof(bool))
    };
    for (Id i = 1; i <= n; ++i) g.rep[i] = i;
    return g;
}

void finish(Gvn *g) {
    free(g->rep);
    free(g->buckets);
    free(g->trail);
    free(g->entries);
    free(g->live);
}

void number(Gvn *g, Id id, Expr *e, Id pinned) {
    if (e->op == DEAD) return;
    if (arity(e->op) == 2 && e->a > e->b) {
        Id t = e->a;
        e->a = e->b;
        e->b = t;
    }
    Id hash = e->op * 2153u + e->a * 3467u + e->b * 1049u + pinned;
    hash = (hash ^ (hash >> 16)) * 2654435761u;
    Id bucket = (hash ^ (hash >> 16)) & g->mask;
    for (Id i = g->buckets[bucket]; i; i = g->entries[i].prev) {
        const Expr *x = (const Expr *)(g->rows + i * g->width);
        if (x->op == e->op && x->a == e->a && x->b == e->b && g->entries[i].pinned == pinned) {
            g->rep[id] = i;
            *e = (Expr){0};
            return;
        }
    }
    g->entries[id] = (Entry){ pinned, g->buckets[bucket] };
    g->buckets[bucket] = id;
    g->trail[g->top++] = bucket;
}

void restore(Gvn *g, Id snapshot) {
    while (g->top > snapshot) {
        Id bucket = g->trail[--g->top];
        g->buckets[bucket] = g->entries[g->buckets[bucket]].prev;
    }
}
