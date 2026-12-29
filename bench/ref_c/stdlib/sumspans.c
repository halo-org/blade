#include "sumspans.h"

/* Count earlier prefixes before recording the current one. This excludes
   the empty span even for a zero target. */
uint64_t sumspans_sample(uint64_t h, unsigned seed, unsigned n, unsigned target) {
    check(seed < 64 && n && n <= 64 && target <= 192, "sum span limits");
    unsigned freq[64*3 + 1] = {1};
    unsigned sum = 0, total = 0;
    for (unsigned i = 0; i < n; ++i) {
        unsigned x = (5*i + 3*seed + (i*i + seed*i)%97)%6;
        unsigned value = x < 3 ? 0 : x - 2;
        sum += value;
        unsigned matches = sum < target ? 0 : freq[sum - target];
        ++freq[sum];
        total += matches;
        h = fold(fold(h, value), matches);
    }
    return fold(h, total);
}
