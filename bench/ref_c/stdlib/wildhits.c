#include "wildhits.h"

uint64_t wildhits_sample(uint64_t h, unsigned seed, unsigned n, unsigned width) {
    check(seed < 64 && n && n <= 64 && width && width <= 9, "wildcard limits");
    unsigned pattern[9], text[64];
    for (unsigned i = 0; i < width; ++i) {
        pattern[i] = (7*seed + 11*i + (13*i*i + seed*i)%71)%5;
        h = fold(h, pattern[i]);
    }
    for (unsigned i = 0; i < n; ++i) {
        text[i] = (19*seed + 5*i + (7*i*i + 3*seed*i)%97)%4;
        h = fold(h, text[i]);
    }
    unsigned count = 0;
    uint64_t hits = 0;
    for (unsigned start = 0; start + width <= n; ++start) {
        unsigned j = 0;
        while (j < width && (!pattern[j] || pattern[j] == 1 + text[start + j])) ++j;
        if (j == width) {
            hits |= UINT64_C(1) << (start + width - 1);
            ++count;
        }
    }
    return fold(fold(h, hits), count);
}
