#include "pulsetaps.h"
#include "pulses.h"

uint64_t pulsetaps_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    for (unsigned width = 1; width <= n; ++width) {
        unsigned expires[33] = {0}, active = 0;
        uint64_t starts = 0, left = 0;
        for (unsigned i = 0; i < n; ++i) {
            active ^= expires[i];
            if (bits[i] == active) continue;
            if (i+width <= n) {
                starts |= UINT64_C(1) << i;
                expires[i+width] = 1;
                active ^= 1;
            } else {
                left |= UINT64_C(1) << i;
            }
        }
        h = fold(fold(h, starts), left);
    }
    return h;
}
