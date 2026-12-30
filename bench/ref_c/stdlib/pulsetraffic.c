#include "pulsetraffic.h"
#include "pulses.h"

uint64_t pulsetraffic_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32], last[32] = {0};
    h = pulses(h, bits, seed, n, level);
    unsigned swaps = 0, rounds = 0;
    for (unsigned t = 1; t < n; ++t) {
        for (unsigned i = 1; i < n; ++i) {
            if (bits[i-1] && !bits[i]) {
                bits[i-1] = 0;
                bits[i] = 1;
                last[i-1] = t;
                ++swaps;
                rounds = t;
                ++i; /* A car cannot move twice in the same round. */
            }
        }
        if (rounds != t) break;
    }
    for (unsigned i = 0; i < n && !bits[i]; ++i) h = fold(h, last[i]);
    return fold(fold(h, swaps), rounds);
}
