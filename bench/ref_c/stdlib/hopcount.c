#include "hopcount.h"

/* Each jump extends an entire reachable prefix. The next layer ends
   at the furthest destination seen in the current prefix. */
uint64_t hopcount_sample(uint64_t h, unsigned seed, unsigned n, unsigned stride) {
    check(seed < 64 && n && n <= 64 && stride && stride <= 9, "hop limits");
    unsigned end = 0, furthest = 0, distance = 0;
    for (unsigned i = 0; i < n; ++i) {
        unsigned jump = 1 + (5*i + 3*seed + (i*i + seed*i)%47)%stride;
        if ((11*seed + 7*i + i*i)%17 < 2) jump = 0;
        if (i > end) {
            end = furthest;
            ++distance;
        }
        if (i <= end && i + jump > furthest) furthest = i + jump;
        h = fold(fold(h, jump), i <= end ? distance : n);
    }
    return h;
}
