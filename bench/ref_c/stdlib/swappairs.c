#include "swappairs.h"

/* A one-based Fenwick tree counts keys at or below the new key. Equal
   keys need no swap, so only the remaining earlier keys contribute. */
uint64_t swappairs_sample(uint64_t h, unsigned seed, unsigned n, unsigned levels) {
    check(seed < 64 && n && n <= 64 && levels && levels <= 256, "swap limits");
    unsigned tree[257] = {0}, total = 0;
    for (unsigned i = 0; i < n; ++i) {
        unsigned key = (11*i + 7*seed + (3*i*i + seed*i + 5)%83)%levels;
        unsigned greater = i;
        for (unsigned j = key + 1; j; j &= j - 1)
            greater -= tree[j];
        for (unsigned j = key + 1; j <= levels; j += j & (0u - j))
            ++tree[j];
        total += greater;
        h = fold(fold(h, key), greater);
    }
    return fold(h, total);
}
