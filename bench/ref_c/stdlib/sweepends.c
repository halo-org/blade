#include "sweepends.h"

uint64_t sweepends_sample(uint64_t h, unsigned seed, unsigned n, unsigned span) {
    int delta[128] = {0};
    check(n && n <= 63 && span && span <= 64, "interval limits");
    for (unsigned i = 0; i < n; ++i) {
        unsigned start = (5*seed + 37*i + i/2)%64;
        unsigned length = 1 + (seed ^ (13*i))%span;
        ++delta[start];
        --delta[start + length];
    }
    int level = 0, high = 0;
    unsigned first = 0, duration = 0, covered = 0, work = 0, runs = 0;
    for (unsigned t = 0; t < 128; ++t) {
        int was_busy = level != 0;
        level += delta[t];
        if (!level) continue;
        if (!was_busy) ++runs;
        if (level > high) {
            first = t;
            high = level;
            duration = 0;
        }
        duration += level == high;
        ++covered;
        work += level;
    }
    check(level == 0 && high > 0 && duration <= covered, "interval balance");
    h = fold(fold(fold(h, high), first), duration);
    return fold(fold(fold(h, covered), work), runs);
}
