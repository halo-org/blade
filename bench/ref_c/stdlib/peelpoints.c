#include "peelpoints.h"

uint64_t peelpoints_sample(uint64_t h, unsigned seed, unsigned n, unsigned side) {
    check(seed < 64 && n >= 1 && n <= 24 && side && side <= 11, "peelpoints limits");
    unsigned x[24], y[24];
    for (unsigned i = 0; i < n; ++i) {
        x[i] = (7*i + 11*seed + (i + 5)*(seed + 3*i + 1)%53)%side;
        y[i] = (13*i + 5*seed + (i + seed + 3)*(i + 2*seed + 7)%61)%side;
        h = fold(fold(h, x[i]), y[i]);
    }
    /* Removing a layer must not expose a new point until the next pass. */
    unsigned layer[24] = {0}, depth = 0, left = n;
    while (left) {
        unsigned before = left;
        ++depth;
        for (unsigned i = 0; i < n; ++i) {
            if (layer[i]) continue;
            int minimal = 1;
            for (unsigned j = 0; j < n; ++j) {
                if (layer[j] && layer[j] < depth) continue;
                if (x[j] <= x[i] && y[j] <= y[i] && (x[j] < x[i] || y[j] < y[i])) {
                    minimal = 0;
                    break;
                }
            }
            if (minimal) {
                layer[i] = depth;
                --left;
            }
        }
        check(left < before, "empty layer");
    }
    for (unsigned i = 0; i < n; ++i) h = fold(h, layer[i]);
    return fold(h, depth);
}
