#include "pulsespray.h"
#include "pulses.h"

uint64_t pulsespray_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32], cost[33] = {0};
    h = pulses(h, bits, seed, n, level);
    for (unsigned i = 0; i < n; ++i) {
        /* Any installed nozzle can cover the last site of the prefix,
           even if its center lies outside it. Solve the uncovered prefix. */
        unsigned best = n;
        for (unsigned j = 0; j < n; ++j) {
            unsigned radius = 2*bits[j];
            if (j+radius < i || i+radius < j) continue;
            unsigned left = j > radius ? j-radius : 0;
            if (cost[left]+1 < best) best = cost[left]+1;
        }
        cost[i+1] = best;
        h = fold(h, best);
    }
    return h;
}
