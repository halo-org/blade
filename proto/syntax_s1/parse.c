#include "s1.h"
#include <stdlib.h>
#include <string.h>

static bool letter(unsigned char c) {
    return (unsigned)((c | 32) - 'a') < 26;
}

static bool digit(unsigned char c) {
    return (unsigned)(c - '0') < 10;
}

static bool space(Tree *t) {
    uint32_t begin = t->cursor;
    while (t->cursor < t->size) {
        char c = t->src[t->cursor];
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n') break;
        ++t->cursor;
    }
    return t->cursor != begin;
}

static bool node(Tree *t, Rule r, unsigned depth);

static bool children(Tree *t, Node *h, Rule r, unsigned depth, bool rest) {
    do {
        bool gap = space(t);
        if (t->cursor == t->size) return false;
        if (rest && t->src[t->cursor] == ')') break;
        Node *child = &t->nodes[t->count];
        if (!gap || !node(t, r, depth + 1)) return false;
        h->flat += 1 + child->flat;
    } while (rest);
    return true;
}

#define IS(s) (h->len == sizeof(s) - 1 && !memcmp(t->src + h->pos, s, sizeof(s) - 1))
#define ONE(r) children(t, h, r, depth, false)
#define REST(r) children(t, h, r, depth, true)
#define SOME(r) (ONE(r) && REST(r))

static bool list(Tree *t, Node *h, unsigned depth) {
    switch (h->rule) {
    case MODULE: return IS("opaque") && ONE(NAME) && ONE(EXPORTS) && SOME(DECL);
    case EXPORTS: return IS("export") && SOME(NAME);
    case DECL:
        if (IS("record")) return ONE(NAME) && SOME(BINDING);
        return IS("fn") && ONE(NAME) && ONE(PARAMS) && ONE(TYPE) && ONE(META)
            && ONE(CAPS) && ONE(EFFECTS) && ONE(BOUNDS) && ONE(REQUIRES)
            && ONE(ENSURES) && ONE(PROOF) && ONE(BODY);
    case PARAMS: return IS("params") && REST(BINDING);
    case BINDING: return ONE(TYPE);
    case TYPE: return (IS("slice") || IS("array") || IS("vec")) && ONE(NAME) && ONE(POS);
    case META: return IS("meta") && ONE(CT) && ONE(BOOL);
    case CAPS: return IS("caps") && REST(CAPABILITY);
    case CAPABILITY:
        if (IS("alloc")) return ONE(NAME) && ONE(POS);
        return (IS("read") || IS("write")) && ONE(NAME);
    case EFFECTS: return IS("effects") && REST(EFFECT);
    case BOUNDS: return IS("bounds") && ONE(STEPS) && ONE(STACK);
    case STEPS: return IS("steps") && ONE(POS);
    case STACK: return IS("stack") && ONE(NAT);
    case REQUIRES: return IS("requires") && SOME(EXPR);
    case ENSURES: return IS("ensures") && SOME(EXPR);
    case PROOF: return IS("proof") && SOME(STEP);
    case STEP:
        if (IS("by")) return ONE(NAME) && REST(EXPR);
        return (IS("show") || IS("decreases")) && ONE(EXPR);
    case BODY: return IS("body") && SOME(STMT);
    case STMT:
        if (IS("let") || IS("var") || IS("set")) return ONE(NAME) && ONE(EXPR);
        if (IS("return")) return ONE(EXPR);
        if (IS("call")) return ONE(NAME) && REST(EXPR);
        if (IS("when")) return ONE(EXPR) && ONE(BODY);
        if (IS("if")) return ONE(EXPR) && ONE(BODY) && ONE(BODY);
        return IS("for") && ONE(NAME) && ONE(EXPR) && ONE(EXPR) && ONE(INVARIANT) && ONE(BODY);
    case INVARIANT: return IS("invariant") && SOME(EXPR);
    case EXPR: return REST(EXPR);
    default: return false;
    }
}

static bool node(Tree *t, Rule r, unsigned depth) {
    if (depth > S1_MAX_DEPTH || t->cursor == t->size || t->count == t->capacity) return false;
    const char *src = t->src;
    bool form = src[t->cursor] == '(';
    if (form) {
        ++t->cursor;
        space(t);
    }
    uint32_t start = t->cursor, i = start;
    if (i == t->size) return false;
    bool number = digit(src[i]);
    if (number) {
        if (form || !(r == EXPR || r == NAT || r == POS)) return false;
        if (src[i] == '0') {
            if (r == POS) return false;
            ++i;
        } else while (i < t->size && digit(src[i])) ++i;
    } else {
        for (;;) {
            if (i == t->size || !letter(src[i])) return false;
            ++i;
            while (i < t->size && (letter(src[i]) || digit(src[i]) || src[i] == '_')) ++i;
            if (i == t->size || src[i] != '.') break;
            ++i;
        }
    }
    t->cursor = i;
    t->tokens += form ? 3 : 1;
    Node *h = &t->nodes[t->count++];
    *h = (Node){start, i - start, t->count, i - start + 2 * form, r};
    if (!form) {
        if (number || r == NAME || r == TYPE || r == EXPR) return true;
        if (r == CT) return IS("ct");
        if (r == BOOL) return IS("true") || IS("false");
        return r == EFFECT && (IS("read") || IS("write") || IS("alloc"));
    }
    if (!list(t, h, depth)) return false;
    space(t);
    if (t->cursor == t->size || src[t->cursor] != ')') return false;
    ++t->cursor;
    h->end = t->count;
    return true;
}

bool parse(Tree *t, const char *src, size_t size) {
    if (size > S1_MAX_BYTES) return false;
    /* Every node takes at least one character and a separator or paren. */
    if (size / 2 + 1 > t->capacity) {
        Node *pool = realloc(t->nodes, (size / 2 + 1) * sizeof(Node));
        if (!pool) return false;
        t->nodes = pool;
        t->capacity = size / 2 + 1;
    }
    t->src = src;
    t->size = size;
    t->cursor = t->tokens = t->count = 0;
    space(t);
    if (!node(t, MODULE, 0)) return false;
    space(t);
    return t->cursor == size;
}
