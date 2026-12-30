#include "shorttags.h"

static int before(const uint8_t *word, unsigned n, unsigned a, unsigned b) {
    unsigned length = n - (a > b ? a : b);
    int cmp = memcmp(word + a, word + b, length);
    return cmp ? cmp < 0 : a > b;
}

uint64_t shorttags_sample(uint64_t h, unsigned seed, unsigned n, unsigned kinds) {
    check(seed < 64 && n && n <= 32 && kinds && kinds <= 17, "short tag limits");
    uint8_t word[32];
    for (unsigned i = 0; i < n; ++i) {
        word[i] = (seed*(i + 7) + 5*i*i + 11*i + (seed*7*i)%37)%kinds;
        h = fold(h, word[i]);
    }
    /* Suffixes sharing any given prefix are consecutive in sorted order. */
    unsigned order[32], shared[32] = {0};
    for (unsigned i = 0; i < n; ++i) {
        unsigned j = i;
        while (j && before(word, n, i, order[j - 1])) {
            order[j] = order[j - 1];
            --j;
        }
        order[j] = i;
    }
    for (unsigned j = 1; j < n; ++j) {
        unsigned a = order[j - 1], b = order[j], len = 0;
        while (a + len < n && b + len < n && word[a + len] == word[b + len]) ++len;
        if (len > shared[a]) shared[a] = len;
        shared[b] = len;
    }
    uint64_t missing = 0;
    for (unsigned i = 0; i < n; ++i) {
        if (shared[i] == n - i) missing |= UINT64_C(1) << i;
        h = fold(h, shared[i] == n - i ? 0 : shared[i] + 1);
    }
    return fold(h, missing);
}
