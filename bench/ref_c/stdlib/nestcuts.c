#include "nestcuts.h"

/* Predict the event stream directly from spans. More and terminal
   states report the cursor but do not supply a token. */
enum kind {
    MORE = 0, ARRAY, OBJECT, END_ARRAY, END_OBJECT,
    TRUE_VALUE = 8, NULL_VALUE = 10, DONE, INVALID, TOO_DEEP
};

static uint64_t cursor(uint64_t h, unsigned kind, unsigned pos, unsigned depth) {
    return fold(fold(fold(h, kind), pos), depth);
}

static uint64_t event(uint64_t h, unsigned kind, unsigned start, unsigned end,
                      unsigned level) {
    h = cursor(h, kind, end, level + (kind == ARRAY || kind == OBJECT));
    return fold(fold(fold(h, start), end), level);
}

static uint64_t stop(uint64_t h, unsigned kind, unsigned pos, unsigned depth) {
    return fold(cursor(h, kind, pos, depth), kind);
}

uint64_t nestcuts_sample(uint64_t h, unsigned seed, unsigned depth, unsigned mode) {
    uint8_t wire[142];
    unsigned spaces = seed%8, start = depth + spaces, pos = start+4;
    memset(wire, '[', depth);
    memset(wire+depth, ' ', spaces);
    memcpy(wire+start, seed%2 ? "null" : "true", 4);
    if (mode == 3) {
        memcpy(wire+pos, ",{}", 3);
        pos += 3;
    }
    unsigned closes = depth - (mode == 2);
    memset(wire+pos, ']', closes);
    if (mode == 1) wire[pos] = '}';
    for (unsigned i = 0; i < pos+closes; ++i) h = fold(h, wire[i]);
    for (unsigned i = 0; i < depth; ++i) h = event(h, ARRAY, i, i+1, i);
    h = cursor(h, MORE, start+1+seed/8%3, depth);
    h = event(h, seed%2 ? NULL_VALUE : TRUE_VALUE, start, start+4, depth);
    if (mode == 1) return stop(h, INVALID, pos, depth);
    if (mode == 3) {
        if (depth == 64) return stop(h, TOO_DEEP, pos-2, depth);
        h = event(h, OBJECT, pos-2, pos-1, depth);
        h = event(h, END_OBJECT, pos-1, pos, depth);
    }
    for (unsigned i = 0; i < closes; ++i)
        h = event(h, END_ARRAY, pos+i, pos+i+1, depth-i-1);
    return stop(h, closes < depth ? INVALID : DONE, pos+closes, depth-closes);
}
