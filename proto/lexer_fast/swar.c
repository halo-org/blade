#include "lex.h"

#define REPEAT(x) (UINT64_C(0x0101010101010101) * (x))
#define HIGH REPEAT(128)

// Clear lane sign bits before adding: neither threshold can carry into the
// next byte. Reject bytes with an original sign bit (not ASCII).
static inline uint64_t range(uint64_t v, unsigned lo, unsigned hi) {
    uint64_t x = v & ~HIGH;
    return (x + REPEAT(128 - lo)) & ~(x + REPEAT(127 - hi)) & ~v & HIGH;
}

static inline uint64_t letters(uint64_t x) {
    return range(x | REPEAT(32), 'a', 'z') | range(x, '0', '9') | range(x, '_', '_');
}

static inline uint64_t gaps(uint64_t x) {
    return range(x, 9, 13) | range(x, ' ', ' ');
}

static inline unsigned prefix(uint64_t good) {
    uint64_t bad = good ^ HIGH;
    // Multiply an isolated byte lane by the reversed index sequence.
    uint64_t first = (bad & (0 - bad)) >> 7;
    return (unsigned)((first * UINT64_C(0x0001020304050607)) >> 56);
}

static inline uint32_t skip(const Byte *s, uint32_t n, uint32_t i, int space) {
    while (i + 8 <= n) {
        uint64_t x = load8(s + i);
        uint64_t good = space ? gaps(x) : letters(x);
        if (good != HIGH) return i + prefix(good);
        i += 8;
    }
    while (i < n && (space ? kind[s[i]] == GAP : word(s[i]))) ++i;
    return i;
}

uint32_t swar(const Byte *s, uint32_t n, Token *out) {
    uint32_t count = 0, i = 0;
    while (i < n) {
        uint32_t start = i;
        Kind k = kind[s[i++]];
        if (k == GAP) {
            if (i < n && kind[s[i]] == GAP) i = skip(s, n, i, 1);
            continue;
        }
        if (k >= IDENT) {
            if (i < n && word(s[i])) i = skip(s, n, i, 0);
            k = classify(s + start, n - start, i - start);
        } else if (k == STRING) i = quoted(s, n, i, &k);
        out[count++] = (Token){start, i - start, k};
    }
    return count;
}
