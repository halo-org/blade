#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "grammar.h"

// Preorder tree: terminals carry byte spans, branches carry child counts.
typedef struct {
    uint32_t tag, pos, size;
} Node;

typedef struct {
    unsigned char *text, *stack;
    Node *tree;
    size_t bytes, tokens, used, capacity, depth;
} Source;

static void *grow(void *p, size_t bytes) {
    void *q = realloc(p, bytes);
    if (!q) { perror("realloc"); exit(2); }
    return q;
}

static inline Node lex(const unsigned char *s, size_t len, size_t pos) {
    while (pos < len && blank[s[pos]]) pos++;
    if (pos == len) return (Node){0, pos, 0};
    size_t begin = pos;
    unsigned state = 1;
    while (pos < len && s[pos] < 128) {
        unsigned next = edge[128*state + s[pos]];
        if (!next) break;
        state = next;
        pos++;
    }
    return (Node){accept[state], begin, pos-begin};
}

static int parse(Source *src) {
    src->used = src->tokens = 0;
    if (!src->depth) src->stack = grow(NULL, src->depth = 256);
    unsigned symbol = START;
    size_t top = 0;
    Node tok = lex(src->text, src->bytes, 0);
    while (tok.tag < START) {
        if (src->used == src->capacity) {
            src->capacity = src->capacity ? 2*src->capacity : 1024;
            src->tree = grow(src->tree, src->capacity * sizeof(Node));
        }
        if (symbol < START) {
            if (symbol != tok.tag) goto fail;
            src->tree[src->used++] = tok;
            src->tokens++;
            tok = lex(src->text, src->bytes, tok.pos + tok.size);
        } else {
            unsigned rule = jumps[(symbol-START)*START + tok.tag];
            if (!rule) goto fail;
            unsigned off = WIDTH*rule;
            unsigned count = rhs[off];
            src->tree[src->used++] = (Node){symbol, 0, count};
            if (count) {
                // Copy the padded RHS in one fixed-width transfer. Keep the
                // first symbol live rather than rereading it through the stack.
                if (top + WIDTH > src->depth)
                    src->stack = grow(src->stack, src->depth *= 2);
                memcpy(src->stack + top, rhs + off + 1, WIDTH - 1);
                top += count - 1;
                symbol = rhs[off + count];
                continue;
            }
        }
        if (!top) {
            if (!tok.tag) return 1;
            goto fail;
        }
        symbol = src->stack[--top];
    }
fail:
    fprintf(stderr, "syntax error at byte %u\n", tok.pos);
    return 0;
}
