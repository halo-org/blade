#include "pulseperiods.h"
#include "pulses.h"

uint64_t pulseperiods_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    /* Read the prefix and its suffixes as low-first binary integers. */
    uint64_t word = 0;
    for (unsigned width = 1; width <= n; ++width) {
        word |= (uint64_t)bits[width-1] << (width-1);
        unsigned period = width, borders = 0;
        for (unsigned shift = 1; shift < width; ++shift) {
            uint64_t mask = (UINT64_C(1) << (width-shift)) - 1;
            if ((word >> shift) == (word & mask)) {
                if (!borders) period = shift;
                ++borders;
            }
        }
        h = fold(fold(h, period), borders);
    }
    return h;
}
