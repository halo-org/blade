#include "pulselanes.h"
#include "pulses.h"

uint64_t pulselanes_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    unsigned ends[32], lanes = 0, starts[2] = {0};
    for (unsigned i = 0; i < n; ++i) {
        /* Reuse a lane ending in the opposite bit before opening
           another. Lanes with equal final bits are interchangeable. */
        unsigned j = 0;
        while (j < lanes && ends[j] == bits[i]) ++j;
        if (j == lanes) {
            ++starts[bits[i]];
            ++lanes;
        }
        ends[j] = bits[i];
        h = fold(fold(h, starts[0]), starts[1]);
    }
    return h;
}
