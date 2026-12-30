#include "wordranks.h"

static uint64_t arrangements(const unsigned *freq, const uint64_t *fact, unsigned n) {
    uint64_t ways = fact[n];
    for (unsigned i = 0; i < 11; ++i) ways /= fact[freq[i]];
    return ways;
}

uint64_t wordranks_sample(uint64_t h, unsigned seed, unsigned n, unsigned kinds) {
    check(seed < 64 && n && n <= 18 && kinds && kinds <= 11, "word rank limits");
    uint8_t word[18];
    uint64_t fact[19] = {1};
    for (unsigned i = 0; i < n; ++i) {
        word[i] = (5*i + seed*7 + (i + 3)*seed*(i + 5)%53)%kinds;
        fact[i + 1] = fact[i]*(i + 1);
        h = fold(h, word[i]);
    }
    for (unsigned length = 1; length <= n; ++length) {
        unsigned freq[11] = {0};
        for (unsigned i = n - length; i < n; ++i) ++freq[word[i]];
        uint64_t total = arrangements(freq, fact, length), rank = 0;
        /* Count permutations by the first position where they precede this suffix. */
        for (unsigned i = n - length; i < n; ++i) {
            for (unsigned c = 0; c < word[i]; ++c) {
                if (!freq[c]) continue;
                --freq[c];
                rank += arrangements(freq, fact, n - i - 1);
                ++freq[c];
            }
            --freq[word[i]];
        }
        h = fold(fold(h, rank), total);
    }
    return h;
}
