#include "beacons.h"

static unsigned gap(unsigned a, unsigned b) {
    return a < b ? b - a : a - b;
}

/* On an open grid the shortest path is the sum of the two axis distances. */
uint64_t beacons_sample(uint64_t h, unsigned seed, unsigned side, unsigned sources) {
    check(side >= 3 && side <= 8 && sources && sources <= 8, "beacon grid");
    unsigned cells = side * side, sites[8];
    for (unsigned i = 0; i < sources; ++i) sites[i] = (seed + 13*i) % cells;
    unsigned peak = 0, count = 0;
    for (unsigned cell = 0; cell < cells; ++cell) {
        unsigned best = cells;
        for (unsigned i = 0; i < sources; ++i) {
            unsigned d = gap(cell/side, sites[i]/side) + gap(cell%side, sites[i]%side);
            if (d < best) best = d;
        }
        if (best > peak) {
            peak = best;
            count = 0;
        }
        if (best == peak) ++count;
        h = fold(h, best);
    }
    return fold(fold(h, peak), count);
}
