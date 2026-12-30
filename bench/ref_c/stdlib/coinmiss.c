#include "coinmiss.h"

/* Walk backward so each coin extends only sums formed without it. */
uint64_t coinmiss_sample(uint64_t h, unsigned seed, unsigned n, unsigned limit) {
    check(seed < 64 && n && n <= 32 && limit && limit <= 29, "coin limits");
    unsigned char reachable[32*29 + 1] = {1};
    unsigned total = 0;
    for (unsigned i = 0; i < n; ++i) {
        unsigned x = 11*i + 7*seed + (5*i*i + 3*i*seed + 13)%97;
        unsigned value = 1 + x%limit;
        h = fold(h, value);
        total += value;
        for (unsigned sum = total; sum >= value; --sum)
            reachable[sum] |= reachable[sum - value];
    }
    unsigned missing = 1;
    while (missing <= total && reachable[missing]) ++missing;
    return fold(h, missing);
}
