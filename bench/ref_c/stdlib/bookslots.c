#include "bookslots.h"

uint64_t bookslots_sample(uint64_t h, unsigned seed, unsigned n, unsigned span) {
    check(seed < 64 && n && n <= 11 && span && span <= 13, "booking limits");
    uint32_t mask[11];
    unsigned ends[11], rewards[11], best[29] = {0};
    for (unsigned i = 0; i < n; ++i) {
        unsigned start = (13*i + 3*seed + (5*i*i + seed*i)%37)%16;
        unsigned width = 1 + (7*seed + 3*i + seed*i)%span;
        mask[i] = ((UINT32_C(1) << width) - 1) << start;
        ends[i] = start + width;
        rewards[i] = 1 + (23*i + 17*seed + (i*i + seed*i)%43)%32;
        h = fold(fold(fold(h, start), ends[i]), rewards[i]);
    }

    /* Enumerate compatible subsets, retaining the best reward for
       each exact finish time before taking prefix maxima. */
    for (unsigned subset = 1; subset < (1u << n); ++subset) {
        uint32_t slots = 0;
        unsigned total = 0, last = 0;
        for (unsigned i = 0; i < n; ++i) {
            if (!(subset & (1u << i))) continue;
            if (slots & mask[i]) { total = 0; break; }
            slots |= mask[i];
            if (ends[i] > last) last = ends[i];
            total += rewards[i];
        }
        if (total > best[last]) best[last] = total;
    }
    unsigned earliest = 0;
    for (unsigned t = 0; t < 29; ++t) {
        if (best[t] > best[earliest]) earliest = t;
        h = fold(h, best[earliest]);
    }
    return fold(h, earliest);
}
