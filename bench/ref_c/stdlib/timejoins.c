#include "timejoins.h"

uint64_t timejoins_sample(uint64_t h, unsigned seed, unsigned n, unsigned step) {
    unsigned stamps[64];
    check(n && n <= 64 && step && step <= 64, "timestamp range");
    stamps[0] = 1 + seed%step;
    for (unsigned i = 1; i < n; ++i)
        stamps[i] = stamps[i-1] + step + (i%3 == 0);
    unsigned probes[] = {0, stamps[n-1]+1, stamps[0], stamps[0]+step/2};
    for (unsigned j = 0; j < 32; ++j) {
        unsigned q = j < 4 ? probes[j] : (seed*11 + j*47) % (stamps[n-1]+step);
        unsigned distance = UINT32_MAX, chosen = 0;
        for (unsigned k = 0; k < n; ++k) {
            unsigned gap = q > stamps[k] ? q - stamps[k] : stamps[k] - q;
            if (gap < distance) {
                chosen = k;
                distance = gap;
            }
        }
        h = fold(fold(fold(fold(h, q), stamps[chosen]), chosen), distance);
    }
    return h;
}
