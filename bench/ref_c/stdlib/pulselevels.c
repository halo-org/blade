#include "pulselevels.h"
#include "pulses.h"

uint64_t pulselevels_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    unsigned distance = 0, ties = 0;
    for (unsigned end = 1; end <= n; ++end) {
        /* A pair of visits spans a unique nonempty interval. Its height
           difference is the number of up steps minus the down steps. */
        int delta = 0;
        for (unsigned j = end; j; --j) {
            delta += bits[j-1] ? 1 : -1;
            distance += (unsigned)(delta < 0 ? -delta : delta);
            if (!delta) ++ties;
        }
        h = fold(fold(h, distance), ties);
    }
    return h;
}
