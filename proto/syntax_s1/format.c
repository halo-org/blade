#include "s1.h"
#include <string.h>

#define WIDTH 88u

typedef struct {
    const Tree *t;
    FILE *out;
    unsigned col;
    bool audit;
} Writer;

static void newline(Writer *w, unsigned indent) {
    fprintf(w->out, "\n%*s", (int)indent, "");
    w->col = indent;
}

static bool named(const Tree *t, const Node *h, const char *name) {
    return h->len == strlen(name) && !memcmp(t->src + h->pos, name, h->len);
}

/* Keep the header on one line when possible; break one clause per
   line after that. Other lists only break when they cannot fit. */
static unsigned header(const Tree *t, const Node *h) {
    switch (h->rule) {
    case MODULE: return 1;
    case DECL: return named(t, h, "fn") ? 3 : UINT32_MAX;
    case PROOF: case BODY: return 0;
    case STMT:
        if (named(t, h, "if") || named(t, h, "when")) return 1;
        if (named(t, h, "for")) return 3;
        break;
    default: break;
    }
    return UINT32_MAX;
}

static void emit(Writer *w, uint32_t n, unsigned indent, unsigned tail) {
    const Node *h = w->t->nodes + n;
    bool list = h->flat != h->len;
    bool wide = w->col + h->flat + tail > WIDTH;
    unsigned keep = header(w->t, h);
    if (list) fputc('(', w->out);
    fwrite(w->t->src + h->pos, 1, h->len, w->out);
    w->col += h->len + list;
    unsigned index = 0;
    for (uint32_t i = n + 1; i < h->end; ) {
        const Node *child = w->t->nodes + i;
        if (w->audit && child->rule == PROOF) break;
        unsigned suffix = child->end == h->end ? tail + 1 : 0;
        bool split = index >= keep || w->col + 1 + child->flat + suffix > WIDTH;
        if (wide && keep == UINT32_MAX && child->flat > child->len) split = true;
        if (split) newline(w, indent + 2);
        else {
            fputc(' ', w->out);
            ++w->col;
        }
        emit(w, i, indent + 2, suffix);
        ++index;
        i = child->end;
    }
    if (list) {
        fputc(')', w->out);
        ++w->col;
    }
}

void format(const Tree *t, FILE *out, bool specs_only) {
    Writer w = {t, out, 0, specs_only};
    if (specs_only) {
        for (uint32_t i = 1; i < t->count; i = t->nodes[i].end) {
            const Node *n = &t->nodes[i];
            if (n->rule != DECL || !named(t, n, "fn")) continue;
            w.col = 0;
            emit(&w, i, 0, 0);
            fputc('\n', out);
        }
    } else {
        emit(&w, 0, 0, 0);
        fputc('\n', out);
    }
}
