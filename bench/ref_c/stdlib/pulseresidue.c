#include "pulseresidue.h"
#include "pulses.h"

uint64_t pulseresidue_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    /* Prepend bits in order of increasing significance. Even the
       longest substring fits in the accumulator without reduction. */
    for (unsigned end = 0; end < n; ++end) {
        uint64_t value = 0;
        unsigned count = 0, longest = 0;
        for (unsigned i = 0; i <= end; ++i) {
            value |= (uint64_t)bits[end-i] << i;
            if (value % 7 == 0) {
                ++count;
                longest = i+1;
            }
        }
        h = fold(fold(h, count), longest);
    }
    return h;
}
