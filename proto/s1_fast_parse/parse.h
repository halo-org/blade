#ifndef S1_PARSE_H
#define S1_PARSE_H
#include "fast.h"
#include <string.h>

typedef struct { uint32_t index, resume; } Frame;
typedef struct {
    const uint8_t *s;
    Arena *a;
    uint32_t n, i, count, state, depth, peak;
    Frame stack[MAX_DEPTH];
} Parser;

/* A single pushdown transition per fused head, atom or close. The high
 * action byte enters a list; the low byte resumes after its matching ')'. */
static inline bool emit(Parser *p, unsigned at, unsigned stop, unsigned token, bool form) {
    unsigned action = actions[p->state][token], i = p->count;
    if (!action || i == p->a->capacity) return false;
    if (form) {
        if (p->depth == MAX_DEPTH) return false;
        p->stack[p->depth++] = (Frame){i, action & 255};
        if (p->depth > p->peak) p->peak = p->depth;
        p->state = action >> 8;
    } else {
        p->state = action;
        p->a->extent[i] = stop | ((uint64_t)(i + 1) << 32);
    }
    p->a->origin[i] = at | (token << 24);
    p->count++;
    return true;
}

static inline bool close_form(Parser *p, unsigned at) {
    if (!p->depth || !actions[p->state][CLOSE]) return false;
    Frame f = p->stack[--p->depth];
    p->a->extent[f.index] = (at + 1) | ((uint64_t)p->count << 32);
    p->state = f.resume;
    return true;
}

static inline bool digit(unsigned x) { return x - '0' < 10; }
static inline bool letter(unsigned x) { return (x | 32u) - 'a' < 26 || x == '_'; }

/* The head hash is perfect on the grammar's keys, not on source input.
 * Always compare length, bytes and (for nine-byte keys) the final byte. */
static inline unsigned keyword(const uint8_t *s, unsigned len, uint64_t bits) {
    if (len > 9) return HEAD;
    if (len < 8) bits &= UINT64_MAX >> (64 - 8*len);
    const Key *k = &keys[bits * MULTIPLIER >> 55];
    if (k->length != len || k->bits != bits || (len == 9 && k->last != s[8])) return HEAD;
    return k->token == TRUE || k->token == FALSE ? INVALID : k->token;
}

static inline unsigned name_tag(const uint8_t *s, unsigned len) {
    if (len == 3 && !memcmp(s, "nil", 3)) return INVALID;
    if (len == 4 && !memcmp(s, "true", 4)) return TRUE;
    if (len == 5 && !memcmp(s, "false", 5)) return FALSE;
    return NAME;
}

static inline bool start(Parser *p, Arena *a, const uint8_t *s, size_t n) {
    a->count = a->cursor = a->peak_depth = 0;
    if (n > MAX_SOURCE || !s || !a->origin || !a->extent) return false;
    p->s = s;
    p->a = a;
    p->n = n;
    p->i = p->count = p->depth = p->peak = 0;
    p->state = 1;
    return true;
}

static inline bool finish(Parser *p, bool ok) {
    p->a->cursor = p->i;
    p->a->peak_depth = p->peak;
    if (!ok || p->depth || p->state) return false;
    p->a->count = p->count;
    return true;
}

unsigned checked_atom(const uint8_t *s, unsigned len, bool form);
bool scan(Parser *p, unsigned limit);
#endif
