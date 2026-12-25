#include "lex.h"
#include <immintrin.h>
#include <string.h>

#ifdef __AVX2__
typedef __m256i Vec;
#define V(op) _mm256_##op
#define EITHER(a,b) _mm256_or_si256(a,b)
#define LOAD(p) _mm256_loadu_si256((const Vec *)(p))
#else
typedef __m128i Vec;
#define V(op) _mm_##op
#define EITHER(a,b) _mm_or_si128(a,b)
#define LOAD(p) _mm_loadu_si128((const Vec *)(p))
#endif
#define BYTE(x) V(set1_epi8)((char)(x))
#define EQ(x,c) V(cmpeq_epi8)(x, BYTE(c))
#define MASK(x) ((uint32_t)V(movemask_epi8)(x))

// Translate the inclusive ASCII interval to a signed range starting at -128.
static inline Vec between(Vec x, int lo, int hi) {
    Vec shifted = V(add_epi8)(x, BYTE(128 - lo));
    return V(cmpgt_epi8)(BYTE(hi - lo - 127), shifted);
}

// Adjust only the relatively rare quote/backslash positions. The prefix
// parity below then yields all continuation bytes, including closing quotes.
static uint64_t string_bits(uint64_t quotes, uint64_t slash, unsigned width,
                            unsigned *inside, unsigned *escaped) {
    if (slash || *escaped) {
        unsigned open = *inside;
        uint64_t bits = quotes | slash;
        quotes = 0;
        if (*escaped) bits &= ~UINT64_C(1);
        *escaped = 0;
        while (bits) {
            unsigned at = __builtin_ctzll(bits);
            uint64_t bit = UINT64_C(1) << at;
            bits &= bits - 1;
            if (!(slash & bit)) {
                quotes |= bit;
                open ^= 1;
            } else if (open) {
                bits &= ~(bit << 1);
                *escaped = at + 1 == width;
            }
        }
    }
    // Prefix XOR, seeded by the preceding block's string state.
    uint64_t after = quotes ^ *inside;
    after ^= after << 1;
    after ^= after << 2;
    after ^= after << 4;
    after ^= after << 8;
    after ^= after << 16;
    after ^= after << 32;
    *inside = (after >> (width - 1)) & 1;
    return after ^ quotes;
}

static inline Vec words_in(Vec x) {
    Vec alpha = between(EITHER(x, BYTE(32)), 'a', 'z');
    return EITHER(EITHER(alpha, between(x, '0', '9')), EQ(x, '_'));
}

static inline Vec spaces_in(Vec x) {
    return EITHER(EQ(x, ' '), between(x, 9, 13));
}

#define PAIR(lo, hi) (MASK(lo) | ((uint64_t)MASK(hi) << sizeof(Vec)))

uint32_t simd(const Byte *s, uint32_t n, Token *out) {
    enum { WIDTH = 2 * sizeof(Vec) };
    uint32_t count = 0, carried = 0;
    unsigned inside = 0, escaped = 0;
    uint64_t previous_word = 0, pending = 0;
    for (uint32_t pos = 0; pos < n; pos += WIDTH) {
        Byte tail[WIDTH];
        const Byte *p = s + pos;
        if (n - pos < WIDTH) {
            memset(tail, ' ', WIDTH);
            memcpy(tail, p, n - pos);
            p = tail;
        }
        Vec lo = LOAD(p), hi = LOAD(p + sizeof(Vec));
        uint64_t words = PAIR(words_in(lo), words_in(hi));
        uint64_t spaces = PAIR(spaces_in(lo), spaces_in(hi));
        uint64_t quotes = PAIR(EQ(lo, '"'), EQ(hi, '"'));
        uint64_t cont = words & ((words << 1) | previous_word);
        if (inside || quotes) {
            uint64_t slash = PAIR(EQ(lo, '\\'), EQ(hi, '\\'));
            uint64_t str = string_bits(quotes, slash, WIDTH, &inside, &escaped);
            spaces &= ~str;
            cont |= str;
        }
        uint64_t valid = UINT64_MAX >> (64 - WIDTH);
        uint64_t active = ~spaces & valid;
        previous_word = (words >> (WIDTH - 1)) & 1;
        // Bit i marks the corresponding source byte. Non-whitespace bytes
        // start tokens unless they continue a word/string. End positions
        // are exclusive, so the first end may belong to a carried start.
        uint64_t starts = active & ~cont;
        uint64_t ends = ((active << 1) | pending) & valid & ~cont;
        if (pending && ends) {
            uint32_t len = pos + __builtin_ctzll(ends) - carried;
            Kind k = classify(s + carried, n - carried, len);
            out[count++] = (Token){carried, len, k};
            ends &= ends - 1;
        }
        while (ends) {
            uint32_t start = pos + __builtin_ctzll(starts);
            uint32_t len = pos + __builtin_ctzll(ends) - start;
            Kind k = classify(s + start, n - start, len);
            out[count++] = (Token){start, len, k};
            starts &= starts - 1;
            ends &= ends - 1;
        }
        if (starts) carried = pos + __builtin_ctzll(starts);
        pending = active >> (WIDTH - 1);
    }
    // Also catches an open string extending through the space-padded tail.
    if (pending) {
        uint32_t len = n - carried;
        Kind k = inside ? ERROR : classify(s + carried, len, len);
        out[count++] = (Token){carried, len, k};
    }
    return count;
}
