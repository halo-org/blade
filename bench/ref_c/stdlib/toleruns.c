#include "toleruns.h"

/* Keep the leftmost feasible start as each new sample arrives. */
uint64_t toleruns_sample(uint64_t h, unsigned seed, unsigned n, unsigned flips) {
    check(seed < 64 && n && n <= 96 && flips <= 96, "run limits");
    unsigned good[96], left = 0, bad = 0, first = 0, best = 0;
    for (unsigned i = 0; i < n; ++i) {
        unsigned x = 11*seed + 7*i + (i*i + 5*seed*i + 7)%103;
        good[i] = x%13 >= 4;
        bad += !good[i];
        while (bad > flips) bad -= !good[left++];
        unsigned width = i + 1 - left;
        if (width > best) {
            first = left;
            best = width;
        }
        h = fold(fold(h, good[i]), width);
    }
    return fold(fold(h, first), best);
}
