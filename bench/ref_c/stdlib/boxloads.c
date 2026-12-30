#include "boxloads.h"

uint64_t boxloads_sample(uint64_t h, unsigned seed, unsigned n, unsigned trucks) {
    check(seed < 64 && n && n <= 27 && trucks && trucks <= 6, "truck limits");
    unsigned sum[28] = {0}, peak[7][28] = {{0}};
    for (unsigned i = 0; i < n; ++i) {
        unsigned w = 1 + (7*i + 13*seed + 5*i*(i + seed + 3)%41)%19;
        sum[i + 1] = sum[i] + w;
        h = fold(h, w);
    }
    /* Try every split before the last load. Empty trucks are allowed. */
    for (unsigned t = 1; t <= trucks; ++t) {
        for (unsigned end = 1; end <= n; ++end) {
            unsigned best = sum[end];
            if (t > 1) {
                for (unsigned j = 1; j < end; ++j) {
                    unsigned last = sum[end] - sum[j], prev = peak[t - 1][j];
                    unsigned cost = last > prev ? last : prev;
                    if (cost < best) best = cost;
                }
            }
            peak[t][end] = best;
        }
    }
    for (unsigned i = 1; i <= n; ++i) h = fold(h, peak[trucks][i]);
    return h;
}
