#include "pulseparts.h"
#include "pulses.h"

uint64_t pulseparts_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    /* Each gap between consecutive ones contributes an independent
       choice of cut. Sum its possible offsets as an arithmetic series. */
    uint64_t ways = 0, offsets = 0;
    unsigned last = 0;
    for (unsigned i = 0; i < n; ++i) {
        if (bits[i]) {
            if (last) {
                unsigned gap = i + 1 - last;
                unsigned sum = (last + i) * gap / 2;
                offsets = offsets * gap + ways * sum;
                ways *= gap;
            } else ways = 1;
            last = i + 1;
        }
        h = fold(fold(h, ways), offsets);
    }
    return h;
}
