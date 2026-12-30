#include "pulsegroup.h"
#include "pulses.h"

uint64_t pulsegroup_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32], size = 0, best = UINT32_MAX, first = 0;
    h = pulses(h, bits, seed, n, level);
    for (unsigned i = 0; i < n; ++i) size += bits[i];
    for (unsigned start = 0; start+size <= n; ++start) {
        /* The excess on the left must cross each cut in the line. */
        unsigned have = 0, need = 0, swaps = 0;
        for (unsigned i = 0; i < n; ++i) {
            have += bits[i];
            need += i >= start && i < start+size;
            swaps += have > need ? have - need : need - have;
        }
        h = fold(h, swaps);
        if (swaps < best) {
            best = swaps;
            first = start;
        }
    }
    return fold(fold(h, best), first);
}
