#include "teamgap.h"

/* Sweep the score histogram. For each upper score, discard complete
   lower buckets as long as there are still enough candidates. */
uint64_t teamgap_sample(uint64_t h, unsigned seed, unsigned n, unsigned members) {
    check(seed < 64 && n && n <= 64 && members && members <= 64, "team limits");
    unsigned counts[64] = {0};
    for (unsigned i = 0; i < n; ++i) {
        unsigned score = (23*i + 5*seed + (i*i + seed*i)%71)%64;
        ++counts[score];
        h = fold(h, score);
    }
    unsigned low = 0, available = 0, best = 64;
    uint64_t starts = 0;
    for (unsigned high = 0; high < 64; ++high) {
        available += counts[high];
        if (available < members) continue;
        while (available - counts[low] >= members) available -= counts[low++];
        if (high - low < best) {
            best = high - low;
            starts = 0;
        }
        if (high - low == best) starts |= UINT64_C(1) << low;
    }
    return fold(fold(h, best), starts);
}
