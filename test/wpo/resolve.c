#include "resolver.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

_Noreturn void fail(const char *format, ...) {
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
    exit(1);
}

static void ident(Name dst, const char *s) {
    if (!isalpha((unsigned char)*s) || strlen(s) >= NAME) fail("invalid identifier");
    for (const char *p = s; *p; ++p)
        if (*p != '_' && !isalnum((unsigned char)*p)) fail("invalid identifier");
    strcpy(dst, s);
}

static uint32_t number(const char *s) {
    uint64_t n = 0;
    for (; *s; ++s) {
        if (*s < '0' || *s > '9') fail("bad decimal word");
        n = n * 10 + (*s - '0');
        if (n > UINT32_MAX) fail("word overflow");
    }
    return (uint32_t)n;
}

static int exported(const char *word, const Module *m) {
    if (!strcmp(word, "public")) return 1;
    if (!strcmp(word, "private") && !m->interface_only) return 0;
    fail("invalid visibility in %s", m->local.name);
}

static void add_name(Name names[], int *n, const char *s) {
    if (*n == DECL) fail("declaration limit");
    for (int i = 0; i < *n; ++i) if (!strcmp(names[i], s)) fail("duplicate declaration %s", s);
    ident(names[(*n)++], s);
}

static void layout(Module *m, char **w) {
    Interface *l = &m->local;
    if (l->ntypes == DECL) fail("type limit");
    for (int i = 0; i < l->ntypes; ++i)
        if (!strcmp(l->types[i].name, w[1])) fail("duplicate type");
    Layout *t = &l->types[l->ntypes++];
    ident(t->name, w[1]);
    t->size = number(w[2]);
    t->align = number(w[3]);
    if (!t->size || t->align < 4 || (t->align & (t->align - 1)) || t->size % t->align)
        fail("invalid layout");
    m->api.types[m->api.ntypes++] = *t;
}

static void field(Module *m, char **w) {
    Interface *l = &m->local;
    if (l->nfields == DECL) fail("field limit");
    int i = 0;
    while (i < l->ntypes && strcmp(l->types[i].name, w[1])) ++i;
    uint32_t off = number(w[4]);
    if (i == l->ntypes || off % 4 || off > l->types[i].size - 4) fail("invalid field layout");
    for (int j = 0; j < l->nfields; ++j) {
        Field *p = &l->fields[j];
        if (!strcmp(p->type, w[1]) && (!strcmp(p->name, w[3]) || p->offset == off))
            fail("duplicate or overlapping field");
    }
    Field *f = &l->fields[l->nfields++];
    ident(f->type, w[1]);
    ident(f->name, w[3]);
    f->offset = off;
    if (exported(w[2], m)) m->api.fields[m->api.nfields++] = *f;
}

static Body *function(Module *m, char **w) {
    Interface *l = &m->local;
    if (l->nfns == DECL || find_fn(l, w[2]) >= 0) fail("duplicate or excess function");
    Signature *s = &l->fns[l->nfns];
    ident(s->name, w[2]);
    s->generic = !strcmp(w[3], "const32");
    if (!s->generic && strcmp(w[3], "unary")) fail("invalid signature");
    s->work = number(w[4]);
    s->post = (Affine){number(w[5]), number(w[6]), number(w[7])};
    if (!s->generic && s->post.k) fail("non-generic parameter in spec");
    if (exported(w[1], m)) m->api.fns[m->api.nfns++] = *s;
    Body *body = calloc(1, sizeof *body);
    if (!body) fail("body allocation failed");
    m->body[l->nfns++] = body;
    return body;
}

static void instruction(Body *body, int n, char **w) {
    if (body->count == OPS) fail("body limit");
    ModuleOp *op = &body->ops[body->count++];
    if (n == 2 && (!strcmp(w[0], "add") || !strcmp(w[0], "mul"))) {
        op->op = *w[0] == 'a' ? MOD_ADD : MOD_MUL;
        op->value = number(w[1]);
    } else if (n == 1 && !strcmp(w[0], "addk")) {
        op->op = ADDK;
    } else if ((n == 3 && !strcmp(w[0], "call")) || (n == 4 && !strcmp(w[0], "apply")) ||
               (n == 4 && !strcmp(w[0], "offset"))) {
        ident(op->module, w[1]);
        ident(op->name, w[2]);
        if (n == 3) op->op = MOD_CALL;
        else if (*w[0] == 'a') { op->op = APPLY; op->value = number(w[3]); }
        else { op->op = OFFSET; ident(op->field, w[3]); }
    } else fail("unknown MIR instruction %s", w[0]);
}

static void parse(Module *m) {
    char *text = strdup(m->source), *lines = NULL;
    if (!text) fail("allocation failed");
    Body *body = NULL;
    for (char *line = strtok_r(text, "\n", &lines); line; line = strtok_r(NULL, "\n", &lines)) {
        char *w[8], *tokens = NULL;
        int n = 0;
        for (char *p = strtok_r(line, " \r\t", &tokens); p; p = strtok_r(NULL, " \r\t", &tokens)) {
            if (n == 8) fail("too many tokens");
            w[n++] = p;
        }
        if (!n) continue;
        if (!*m->local.name) {
            if (n != 2 || strcmp(w[0], "module")) fail("missing module");
            ident(m->local.name, w[1]);
            ident(m->api.name, w[1]);
        } else if (body) {
            if (n == 1 && !strcmp(w[0], "end")) body = NULL;
            else if (m->interface_only) fail("body in interface");
            else instruction(body, n, w);
        } else if (!m->interface_only && n == 2 && !strcmp(w[0], "use")) {
            add_name(m->deps, &m->ndeps, w[1]);
        } else if (!m->interface_only && n == 2 && !strcmp(w[0], "trust")) {
            add_name(m->trust, &m->ntrust, w[1]);
        } else if (n == 4 && !strcmp(w[0], "type")) layout(m, w);
        else if (n == 5 && !strcmp(w[0], "field")) field(m, w);
        else if (n == 8 && !strcmp(w[0], "fn")) body = function(m, w);
        else fail("invalid declaration %s", w[0]);
    }
    if (body || !*m->local.name) fail("incomplete module");
    free(text);
}

static const char marker[] = "\n==certificate==\n";
static const char proof_header[] = "bproof 1\n";

static Module *load(const char *path) {
    Module *m = calloc(1, sizeof *m);
    FILE *file = fopen(path, "rb");
    if (!m || !file || fseek(file, 0, SEEK_END)) fail("cannot open %s", path);
    long size = ftell(file);
    if (size < 1 || size > 4 * 1024 * 1024) fail("invalid file size");
    rewind(file);
    char *src = malloc((size_t)size + 1);
    if (!src || fread(src, 1, size, file) != (size_t)size || fclose(file) || memchr(src, 0, size))
        fail("invalid input %s", path);
    src[size] = 0;
    const char *ext = strrchr(path, '.');
    if (ext && !strcmp(ext, ".bproof")) {
        if (strncmp(src, proof_header, strlen(proof_header))) fail("invalid proof header");
        char *p = strstr(src, marker);
        if (!p) fail("missing certificate");
        *p = 0;
        m->saved = strdup(p + strlen(marker));
        if (!m->saved) fail("allocation failed");
        m->cached = 1;
        memmove(src, src + strlen(proof_header), strlen(src + strlen(proof_header)) + 1);
    } else if (ext && !strcmp(ext, ".biface")) {
        if (strncmp(src, "biface 1\n", 9)) fail("invalid interface header");
        m->interface_only = 1;
        memmove(src, src + 9, strlen(src + 9) + 1);
    } else if (!ext || strcmp(ext, ".blade")) fail("expected .blade, .biface or .bproof");
    m->source = src;
    parse(m);
    return m;
}

static void release_module(Module *m) {
    for (int i = 0; i < m->local.nfns; ++i) free(m->body[i]);
    free(m->source);
    free(m->saved);
    free(m->certificate);
    free(m);
}

Module *lookup(const World *w, const char *name) {
    for (int i = 0; i < w->count; ++i)
        if (!strcmp(w->modules[i]->api.name, name)) return w->modules[i];
    fail("missing explicit dependency %s", name);
}

static void visit(const World *w, Module *m) {
    if (m->state == 2) return;
    if (m->state == 1) fail("module cycle at %s", m->api.name);
    m->state = 1;
    const Interface *imports[DECL];
    for (int i = 0; i < m->ndeps; ++i) {
        Module *dep = lookup(w, m->deps[i]);
        visit(w, dep);
        imports[i] = &dep->api;
    }
    if (!m->interface_only) verify(m, imports);
    m->state = 2;
}

void resolve(World *w, int count, char **paths) {
    w->count = 0;
    for (int i = 0; i < count; ++i) {
        Module *m = load(paths[i]);
        int j = 0;
        while (j < w->count && strcmp(w->modules[j]->api.name, m->api.name) < 0) ++j;
        if (j < w->count && !strcmp(w->modules[j]->api.name, m->api.name)) {
            Module *prev = w->modules[j];
            if (m->interface_only == prev->interface_only || memcmp(&prev->api, &m->api, sizeof m->api))
                fail("duplicate or conflicting module %s", m->api.name);
            if (m->interface_only) release_module(m);
            else { release_module(prev); w->modules[j] = m; }
        } else {
            if (w->count == MODULES) fail("module limit");
            for (int k = w->count++; k > j; --k) w->modules[k] = w->modules[k-1];
            w->modules[j] = m;
        }
    }
    for (int i = 0; i < w->count; ++i) visit(w, w->modules[i]);
}

void dispose(World *w) {
    for (int i = 0; i < w->count; ++i) release_module(w->modules[i]);
    w->count = 0;
}

static FILE *create(const char *dir, const char *name, const char *ext) {
    char path[4096];
    if (snprintf(path, sizeof path, "%s/%s.%s", dir, name, ext) >= (int)sizeof path) fail("path limit");
    FILE *f = fopen(path, "wb");
    if (!f) fail("cannot create %s", path);
    return f;
}

static void proof(FILE *f, const Module *m) {
    fprintf(f, "%s%s%s%s", proof_header, m->source, marker, m->certificate);
}

void publish(const World *w, const char *dir) {
    for (int i = 0; i < w->count; ++i) {
        const Module *m = w->modules[i];
        if (m->cached || m->interface_only) continue;
        FILE *iface = create(dir, m->api.name, "biface");
        write_api(iface, &m->api);
        if (ferror(iface) || fclose(iface)) fail("interface write failed");
        FILE *cert = create(dir, m->api.name, "bproof");
        proof(cert, m);
        if (ferror(cert) || fclose(cert)) fail("proof write failed");
    }
}

// Deterministic, length-framed copies, including modules removed by DCE.
void trust_bundle(FILE *out, const World *w) {
    for (int i = 0; i < w->count; ++i) {
        const Module *m = w->modules[i];
        size_t size = strlen(proof_header) + strlen(m->source) + strlen(marker) + strlen(m->certificate);
        fprintf(out, "module %s %zu\n", m->api.name, size);
        proof(out, m);
    }
}
