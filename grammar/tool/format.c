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

static unsigned header(const Node *h) {
    switch (h->rule) {
    case MODULE: case IF: case WHEN: case WHILE: return 1;
    case STRUCT: case ENUM: return 2;
    case FN: case FOR: return 3;
    case SPEC: case PROOF: case BODY: return 0;
    default: return UINT32_MAX;
    }
}

static void emit(Writer *w, uint32_t n, unsigned indent, unsigned tail) {
    const Node *h = w->t->nodes + n;
    bool list = h->flat != h->len;
    bool wide = w->col + h->flat + tail > WIDTH;
    unsigned keep = header(h);
    // Audit keeps short contracts together; source formatting is unchanged.
    if (w->audit && h->rule == SPEC) keep = 2;
    if (list) fputc('(', w->out);
    fwrite(w->t->src + h->pos, 1, h->len, w->out);
    w->col += h->len + list;
    unsigned index = 0;
    for (uint32_t i = n + 1; i < h->end; ) {
        const Node *child = w->t->nodes + i;
        if (w->audit && (child->rule == PROOF || child->rule == BODY)) break;
        unsigned suffix = child->end == h->end ? tail + 1 : 0;
        bool pair = w->audit && h->rule == FN && child->rule == BOUNDS;
        bool split = (!pair && index >= keep) || w->col + 1 + child->flat + suffix > WIDTH;
        if (wide && keep == UINT32_MAX && child->flat > child->len) split = true;
        if ((h->rule == MODULE && index >= 3) || (h->rule == FN && child->rule == BODY))
            fputc('\n', w->out);  // Both boundaries already force a line break.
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
            if (n->rule != FN && n->rule != AXIOM &&
                !(n->rule == STRUCT && t->nodes[i+5].rule == INV)) continue;
            w.col = 0;
            emit(&w, i, 0, 0);
            fputc('\n', out);
        }
    } else {
        emit(&w, 0, 0, 0);
        fputc('\n', out);
    }
}
