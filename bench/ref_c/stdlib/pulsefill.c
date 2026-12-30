#include "pulsefill.h"
#include "pulses.h"

uint64_t pulsefill_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    uint64_t state = 0, mask = (UINT64_C(1) << n) - 1;
    for (unsigned i = 0; i < n; ++i) state |= (uint64_t)bits[i] << i;
    for (unsigned r = 0; r < n; ++r) {
        uint64_t left = ((state << 1) & mask) | (state >> (n-1));
        uint64_t right = (state >> 1) | ((state & 1) << (n-1));
        unsigned lit = 0, runs = state == mask;
        for (uint64_t x = state; x; x &= x-1) ++lit;
        for (uint64_t x = state & ~left; x; x &= x-1) ++runs;
        h = fold(fold(h, lit), runs);
        state |= left | right;
    }
    return h;
}
