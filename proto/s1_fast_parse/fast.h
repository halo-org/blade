#ifndef FAST_S1_H
#define FAST_S1_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "grammar.h"

enum { MAX_SOURCE = 1u << 24, MAX_DEPTH = 256 };
/* Two parallel, preallocated columns in preorder. A node covers the exact
 * byte range [begin,end), including parentheses. Its children occupy
 * [node+1,next) with the list head fused into the node, as in S1. */
typedef struct {
    uint32_t *origin; /* byte start + 8-bit token */
    uint64_t *extent; /* exclusive byte end + exclusive subtree end */
    uint32_t capacity, count, cursor, peak_depth;
} Arena;
static inline uint32_t begin(const Arena *a, unsigned i) { return a->origin[i] & 0xffffff; }
static inline unsigned tag(const Arena *a, unsigned i) { return a->origin[i] >> 24; }
static inline uint32_t end(const Arena *a, unsigned i) { return a->extent[i]; }
static inline uint32_t next(const Arena *a, unsigned i) { return a->extent[i] >> 32; }

typedef bool (*Parse)(Arena *, const uint8_t *, size_t);
bool scalar(Arena *, const uint8_t *, size_t);
bool sse2(Arena *, const uint8_t *, size_t);
bool avx2(Arena *, const uint8_t *, size_t);

#endif
