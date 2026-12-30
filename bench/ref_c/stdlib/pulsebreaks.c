#include "pulsebreaks.h"
#include "pulses.h"

uint64_t pulsebreaks_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    unsigned costs[32][2];
    for (unsigned cap = 2; cap <= 3; ++cap) {
        /* Track the last bit and the length of its current run. */
        unsigned cost[2][4] = {{0}};
        for (unsigned i = 0; i < n; ++i) {
            unsigned next[2][4] = {{0}}, best = n;
            for (unsigned bit = 0; bit < 2; ++bit) {
                unsigned flip = bits[i] != bit;
                unsigned change = i ? n : 0;
                for (unsigned r = 1; r <= cap && r <= i; ++r)
                    if (cost[1-bit][r] < change) change = cost[1-bit][r];
                next[bit][1] = change+flip;
                for (unsigned r = 2; r <= cap; ++r)
                    next[bit][r] = cost[bit][r-1]+flip;
            }
            for (unsigned bit = 0; bit < 2; ++bit) {
                for (unsigned r = 1; r <= cap && r <= i+1; ++r) {
                    cost[bit][r] = next[bit][r];
                    if (cost[bit][r] < best) best = cost[bit][r];
                }
            }
            costs[i][cap-2] = best;
        }
    }
    for (unsigned i = 0; i < n; ++i) h = fold(fold(h, costs[i][0]), costs[i][1]);
    return h;
}
