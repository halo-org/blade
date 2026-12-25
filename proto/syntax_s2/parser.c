#include "syntax.h"
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    Tree *tree;
    const char *input, *start, *next, *end;
    unsigned depth;
    enum Tag tag;
    jmp_buf rejected;
} Parser;

static _Noreturn void fail(Parser *p) {
    p->tree->error = p->start - p->input;
    longjmp(p->rejected, 1);
}

static int keyword(const char *, size_t);
static int symbol(Parser *, unsigned char);

static int letter(unsigned char c) {
    return (unsigned)((c | 32) - 'a') < 26 || c == '_';
}

static int digit(unsigned char c) {
    return (unsigned)(c - '0') < 10;
}

static void lex(Parser *p) {
    const char *s = p->next;
    while (s < p->end && (*s == ' ' || *s == '\n' || *s == '\t' || *s == '\r')) ++s;
    p->start = s;
    if (s == p->end) {
        p->tag = END;
        return;
    }
    unsigned char c = *s++;
    if (letter(c)) {
        while (s < p->end && (letter(*s) || digit(*s))) ++s;
        p->tag = keyword(p->start, s - p->start);
    } else if (digit(c)) {
        while (s < p->end && digit(*s)) ++s;
        if ((c == '0' && s - p->start > 1) || (s < p->end && letter(*s))) fail(p);
        p->tag = NAT;
    } else {
        p->next = s;
        p->tag = symbol(p, c);
        return;
    }
    p->next = s;
}

static size_t append(Parser *p, Node node) {
    Tree *t = p->tree;
    if (t->count == t->capacity) {
        if (t->capacity >= UINT32_MAX / 2) fail(p);
        size_t cap = t->capacity ? t->capacity * 2 : 512;
        Node *nodes = realloc(t->nodes, cap * sizeof(Node));
        if (!nodes) fail(p);
        t->nodes = nodes;
        t->capacity = cap;
    }
    t->nodes[t->count] = node;
    return t->count++;
}

static void take(Parser *p, enum Tag tag) {
    if (p->tag != tag) fail(p);
    append(p, (Node){p->start, p->next - p->start, tag});
    ++p->tree->tokens;
    lex(p);
}

static size_t enter(Parser *p, enum Tag tag) {
    if (++p->depth > 1024) fail(p);
    return append(p, (Node){NULL, 0, tag});
}

static void leave(Parser *p, size_t root) {
    p->tree->nodes[root].length = p->tree->count - root;
    --p->depth;
}

#include "predict.inc"

int parse(Tree *tree, const char *input, size_t length) {
    Parser p = {.tree = tree, .input = input, .next = input, .end = input + length};
    tree->count = tree->tokens = tree->error = 0;
    if (length > UINT32_MAX) return 0;
    if (setjmp(p.rejected)) return 0;
    lex(&p);
    parse_file(&p);
    if (p.tag != END) fail(&p);
    return 1;
}
