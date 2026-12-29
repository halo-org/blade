#include "catchment.h"

/* Flood each horizontal level between the first and last solid bars. */
uint64_t catchment_sample(uint64_t h, unsigned seed, unsigned n, unsigned levels) {
    check(seed < 64 && n && n <= 64 && levels && levels <= 64, "catchment limits");
    unsigned bars[64], depth[64] = {0};
    for (unsigned i = 0; i < n; ++i) {
        bars[i] = (31*seed + 23*i + (i*i + 7*i*seed)%127)%levels;
        h = fold(h, bars[i]);
    }
    for (unsigned level = 1; level < levels; ++level) {
        unsigned lo = 0, hi = n;
        while (lo < hi && bars[lo] < level) ++lo;
        while (lo < hi && bars[hi-1] < level) --hi;
        for (unsigned i = lo; i < hi; ++i) depth[i] += bars[i] < level;
    }
    unsigned total = 0, peak = 0, wet = 0;
    uint64_t mask = 0;
    for (unsigned i = 0; i < n; ++i) {
        if (!depth[i]) continue;
        mask |= UINT64_C(1) << i;
        ++wet;
        total += depth[i];
        if (peak < depth[i]) peak = depth[i];
    }
    return fold(fold(fold(fold(h, mask), total), peak), wet);
}
