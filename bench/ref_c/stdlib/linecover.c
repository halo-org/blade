#include "linecover.h"

/* A requested last site needs a covering interval. Ending it there
   leaves the shortest possible prefix for the other intervals. */
uint64_t linecover_sample(uint64_t h, unsigned seed, unsigned n, unsigned width) {
    check(seed < 64 && n && n <= 64 && width && width <= 64, "line cover limits");
    unsigned cost[65] = {0};
    uint64_t sites = 0;
    for (unsigned i = 0; i < n; ++i) {
        if ((3*i + 7*seed + (i*i + seed*i)%47)%17 < 7) {
            sites |= UINT64_C(1) << i;
            cost[i + 1] = 1 + cost[i + 1 > width ? i + 1 - width : 0];
        } else {
            cost[i + 1] = cost[i];
        }
    }
    h = fold(h, sites);
    for (unsigned j = 1; j <= n; ++j) h = fold(h, cost[j]);
    return h;
}
