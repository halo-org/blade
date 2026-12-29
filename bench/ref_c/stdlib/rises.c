#include "rises.h"

/* Scan all possible predecessors. Equal values cannot extend the subsequence. */
uint64_t rises_sample(uint64_t h, unsigned seed, unsigned n, unsigned kinds) {
    check(seed < 64 && n && n <= 64 && kinds && kinds <= 257, "rise limits");
    uint64_t records = 0;
    unsigned values[64], lengths[64], best = 0;
    for (unsigned i = 0; i < n; ++i) {
        values[i] = (17*i + 11*seed + (3*i*i + 5*seed*i)%101)%kinds;
        lengths[i] = 1;
        for (unsigned j = 0; j < i; ++j)
            if (values[j] < values[i] && lengths[j] >= lengths[i]) lengths[i] = lengths[j] + 1;
        if (best < lengths[i]) {
            best = lengths[i];
            records |= UINT64_C(1) << i;
        }
        h = fold(fold(h, values[i]), lengths[i]);
    }
    return fold(fold(h, records), best);
}
