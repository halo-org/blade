#include "clocksteps.h"

/* Track the distance from UINT64_MAX. The virtual clock can reach zero
   distance, but the host reserves that reading for failure. */
uint64_t clocksteps_sample(uint64_t h, unsigned seed, unsigned gap, unsigned step) {
    uint64_t left = 1 + gap + seed;
    for (unsigned i = 0; i < 32; ++i) {
        h = fold(h, UINT64_MAX - (left ? left : 1));
        left = step < left ? left - step : 0;
        h = fold(h, UINT64_MAX - (left ? left : 1));
        h = fold(h, UINT64_MAX - left);
    }
    return fold(fold(h, UINT64_MAX), UINT64_MAX);
}
