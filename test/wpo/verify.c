#include "resolver.h"
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

int find_fn(const Interface *view, const char *name) {
    for (int i = 0; i < view->nfns; ++i)
        if (!strcmp(view->fns[i].name, name)) return i;
    return -1;
}

void write_api(FILE *out, const Interface *view) {
    fprintf(out, "biface 1\nmodule %s\n", view->name);
    for (int i = 0; i < view->ntypes; ++i) {
        const Layout *t = &view->types[i];
        fprintf(out, "type %s %u %u\n", t->name, t->size, t->align);
    }
    for (int i = 0; i < view->nfields; ++i) {
        const Field *f = &view->fields[i];
        fprintf(out, "field %s public %s %u\n", f->type, f->name, f->offset);
    }
    for (int i = 0; i < view->nfns; ++i) {
        const Signature *s = &view->fns[i];
        fprintf(out, "fn public %s %s %u %u %u %u\nend\n", s->name,
                s->generic ? "const32" : "unary", s->work, s->post.x, s->post.k, s->post.c);
    }
}

static const Interface *visible(const Module *own, const Interface *imports[], const char *name) {
    if (!strcmp(own->local.name, name)) return &own->local;
    for (int i = 0; i < own->ndeps; ++i)
        if (!strcmp(imports[i]->name, name)) return imports[i];
    fail("undeclared import %s in %s", name, own->local.name);
}

static uint32_t offset(const Interface *view, const ModuleOp *op) {
    for (int i = 0; i < view->nfields; ++i) {
        const Field *field = &view->fields[i];
        if (!strcmp(field->type, op->name) && !strcmp(field->name, op->field))
            return field->offset;
    }
    fail("invisible field %s.%s.%s", op->module, op->name, op->field);
}

// Exact symbolic execution of total straight-line modular arithmetic.
// Each ordinary instruction costs 1; calls add the public callee bound.
// Only earlier local definitions and verified DAG predecessors may be used.
static void prove(FILE *out, Module *own, const Interface *imports[], int index) {
    const Signature *s = &own->local.fns[index];
    Body *body = own->body[index];
    Affine a = {1, 0, 0};
    uint64_t work = 0;
    fprintf(out, "prove %s %s %u %u %u %u\n", s->name, s->generic ? "const32" : "unary",
            s->work, s->post.x, s->post.k, s->post.c);
    for (int i = 0; i < body->count; ++i) {
        ModuleOp *op = &body->ops[i];
        ++work;
        switch (op->op) {
        case OFFSET:
            op->value = offset(visible(own, imports, op->module), op);
            a.c += op->value;
            break;
        case MOD_ADD: a.c += op->value; break;
        case MOD_MUL: a.x *= op->value; a.k *= op->value; a.c *= op->value; break;
        case ADDK:
            if (!s->generic) fail("unbound const parameter in %s", s->name);
            ++a.k;
            break;
        case MOD_CALL: case APPLY: {
            const Interface *v = visible(own, imports, op->module);
            int j = find_fn(v, op->name);
            if (j < 0) fail("invisible function %s.%s", op->module, op->name);
            if (v == &own->local && j >= index) fail("recursive or forward local call");
            const Signature *callee = &v->fns[j];
            if (callee->generic != (op->op == APPLY)) fail("signature mismatch %s", op->name);
            Affine p = callee->post;
            a = (Affine){p.x * a.x, p.x * a.k, p.x * a.c + p.k * op->value + p.c};
            work += callee->work;
            break;
        }
        }
        fprintf(out, "step %d %s:%s:%s %u => %u %u %u %" PRIu64 "\n", op->op,
                op->module, op->name, op->field, op->value, a.x, a.k, a.c, work);
    }
    if (work > s->work) fail("resource bound exceeded in %s.%s", own->local.name, s->name);
    if (a.x != s->post.x || a.k != s->post.k || a.c != s->post.c)
        fail("invalid specification in %s.%s", own->local.name, s->name);
}

// A certificate binds exact imported contracts, not implementation hashes.
// Replay is mandatory even for cached bodies. No signatures or trusted cache.
void verify(Module *own, const Interface *imports[]) {
    size_t n;
    FILE *out = open_memstream(&own->certificate, &n);
    if (!out) fail("certificate allocation failed");
    fprintf(out, "verified %s\n", own->local.name);
    for (int i = 0; i < own->ntrust; ++i) fprintf(out, "trust %s\n", own->trust[i]);
    write_api(out, &own->api);
    for (int i = 0; i < own->ndeps; ++i) write_api(out, imports[i]);
    for (int i = 0; i < own->local.nfns; ++i) prove(out, own, imports, i);
    if (ferror(out) || fclose(out)) fail("certificate generation failed");
    if (own->cached && strcmp(own->certificate, own->saved))
        fail("stale or altered certificate for %s", own->local.name);
}
