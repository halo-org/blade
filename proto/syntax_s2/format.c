#include "syntax.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    char *out;
    size_t size, capacity;
    unsigned lines, audit;
    const Node *prev;
} Printer;

static void reserve(Printer *p, size_t n) {
    if (p->size + n > p->capacity) {
        p->capacity = 2 * (p->size + n);
        p->out = realloc(p->out, p->capacity);
        if (!p->out) abort();
    }
}

static void line(Printer *p, unsigned depth) {
    reserve(p, 2 * depth + 1);
    p->out[p->size++] = '\n';
    memset(p->out + p->size, ' ', 2 * depth);
    p->size += 2 * depth;
    ++p->lines;
    p->prev = NULL;
}

static int glue(const Node *prev, const Node *t, enum Tag parent, unsigned i) {
    char c = *t->text;
    if (prev->length == 1 && strchr("([.@", *prev->text)) return 1;
    if (t->length == 1 && strchr(".,:;)]", c)) return 1;
    if (c == '(')
        return parent == N_params || parent == N_binders || parent == N_call || parent == N_attribute;
    return c == '[' && (parent == N_index || (parent == N_type && i));
}

static void render(Printer *p, const Node *node, unsigned depth) {
    unsigned start = p->lines, count = 0;
    enum Tag previous = END;
    enum Tag parent = node->tag;
    for (const Node *t = node + 1; t < node + node->length; ++count) {
        unsigned indent = depth;
        switch (parent) {
        case N_file:
            if (t->tag == N_declaration) {
                if (t[1].tag == N_function && previous == N_declaration) line(p, 0);
                line(p, ++indent);
            } else if (t + 1 == node + node->length) line(p, depth);
            break;
        case N_function:
            if (count) line(p, depth);
            break;
        case N_signature:
            if (t->tag == N_using || t->tag == N_effects || t->tag == N_bounds ||
                t->tag == N_requires || t->tag == N_ensures) line(p, ++indent);
            else if (count && (t->tag == N_attribute || t->tag == K_let))
                line(p, depth);
            break;
        case N_block: case N_suite: case N_proof: case N_match:
            if (t->tag == N_statement || t->tag == N_step || t->tag == N_arm ||
                (parent == N_block && t->tag == N_expr)) line(p, ++indent);
            else if (t->tag == K_end || t->tag == K_done) line(p, depth);
            break;
        case N_range: case N_loop:
            if (t->tag == N_invariant || t->tag == K_decreases) line(p, ++indent);
            if (t->tag == N_suite && p->lines > start) line(p, depth);
            break;
        default: break;
        }
        previous = t->tag;
        if (t->text) {
            reserve(p, (size_t)t->length + 1);
            if (p->prev && !glue(p->prev, t, parent, count)) p->out[p->size++] = ' ';
            memcpy(p->out + p->size, t->text, t->length);
            p->size += t->length;
            p->prev = t++;
        } else {
            render(p, t, indent);
            t += t->length;
        }
    }
    if (parent == N_signature) p->audit += p->lines - start + 1;
}

char *format(const Tree *tree, unsigned *audit) {
    Printer p = {0};
    render(&p, tree->nodes, 0);
    line(&p, 0);
    reserve(&p, 1);
    p.out[p.size] = 0;
    *audit = p.audit;
    return p.out;
}
