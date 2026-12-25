#include "front.h"
#include "s1.h"
#include "dfa.h"
#include <stdlib.h>
#include <string.h>

_Static_assert(sizeof(actions)/sizeof(*actions) == PARSER_SIZE, "grammar drift");
_Static_assert(S1_MAX_BYTES <= SIZE_MAX / sizeof(Event), "arena byte size");
_Static_assert(S1_MAX_BYTES < UINT32_MAX, "cursor increments");

typedef struct { uint32_t index, resume; } Frame;

static bool space(unsigned c) { return c == 32 || c == 9 || c == 10 || c == 13; }
static bool boundary(unsigned c) { return space(c) || c == '(' || c == ')'; }
static bool opening(unsigned tok) { return tok < CLOSE || tok == HEAD; }

bool front(Ast *out, const unsigned char *src, size_t n) {
    Frame stack[S1_MAX_DEPTH];
    uint32_t i = 0, depth = 0, used = 0, state = 1;
    out->count = 0;
    if (n > S1_MAX_BYTES) return false;
    if (out->capacity < n) {
        Event *events = realloc(out->events, n*sizeof(Event));
        if (!events) return false;
        out->events = events;
        out->capacity = n;
    }
    // Invariant: used <= i <= n. Each frame indexes an already-written
    // opener and contains a valid sibling continuation. No recursion.
    while (i < n) {
        unsigned c = src[i];
        if (space(c)) { ++i; continue; }
        unsigned token;
        uint32_t start = i;
        if (c == ')') {
            ++i;
            token = CLOSE;
        } else {
            unsigned q = 1;
            if (c == '(') {
                q = delta[q]['('];
                ++i;
                while (i < n && space(src[i])) ++i;
                start = i;
            }
            while (i < n) {
                unsigned next = delta[q][src[i]];
                if (!next) break;
                q = next;
                ++i;
            }
            token = final[q];
            if (i == start || token == INVALID || (i < n && !boundary(src[i]))) return false;
        }
        unsigned action = actions[state][token];
        if (!action) return false;
        out->events[used] = (Event){start, i-start, used+1, token};
        if (token == CLOSE) {
            if (!depth) return false;
            Frame f = stack[--depth];
            out->events[f.index].end = used+1;
            state = f.resume;
        } else if (opening(token)) {
            if (depth == S1_MAX_DEPTH) return false;
            stack[depth++] = (Frame){used, action & 255};
            state = action >> 8;
        } else state = action;
        ++used;
    }
    if (depth || state) return false;
    out->text = src;
    out->count = used;
    out->bytes = i;
    return true;
}

// Reinsert '(' for a fused head. Only two adjacent word tokens need an
// extra delimiter, already paid for by at least one input space. Unlike
// indentation, this cannot cause reparse to exceed the input byte limit.
size_t compact(const Ast *tree, unsigned char *dst, size_t capacity) {
    if (capacity < tree->bytes) return 0;
    uint32_t used = 0;
    bool word = false;
    for (uint32_t i = 0; i < tree->count; ++i) {
        Event e = tree->events[i];
        unsigned char punctuation = prefix[word][e.token];
        if (punctuation) dst[used++] = punctuation;
        memcpy(dst+used, tree->text+e.pos, e.len);
        used += e.len;
        word = e.token != CLOSE;
    }
    return used;
}

// Bind universal safety obligations to the same constants as the reader.
const int max_bytes = S1_MAX_BYTES, max_depth = S1_MAX_DEPTH;
const int states = PARSER_SIZE, dfa_size = DFA_SIZE, tokens = INVALID;
