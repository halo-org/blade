#include "pulseperms.h"
#include "pulses.h"

uint64_t pulseperms_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    uint64_t choose[34] = {1, 1}, ways[34] = {0, 1};
    for (unsigned size = 2; size <= n+1; ++size) {
        for (unsigned j = size; j > 0; --j) choose[j] += choose[j-1];
        /* Start with the increasing permutation. At each required descent
           split off an increasing tail, then exclude the joins that rise. */
        uint64_t count = 1;
        for (unsigned j = 1; j < size; ++j)
            if (bits[j-1]) count = choose[j]*ways[j] - count;
        ways[size] = count;
        h = fold(h, count);
    }
    return h;
}
