#include "midpairs.h"

uint64_t midpairs_sample(uint64_t h, unsigned seed, unsigned n, unsigned side) {
    check(seed < 64 && n >= 4 && n <= 16 && side && side <= 11, "midpairs limits");
    unsigned x[16], y[16];
    for (unsigned i = 0; i < n; ++i) {
        x[i] = (7*i + 11*seed + (i + 5)*(seed + 3*i + 1)%53)%side;
        y[i] = (13*i + 5*seed + (i + seed + 3)*(i + 2*seed + 7)%61)%side;
        h = fold(fold(h, x[i]), y[i]);
    }
    /* Every four indices admit exactly three pairings. */
    unsigned total = 0;
    for (unsigned d = 0; d < n; ++d) {
        unsigned count = 0;
        for (unsigned c = 0; c < d; ++c) {
            for (unsigned b = 0; b < c; ++b) {
                for (unsigned a = 0; a < b; ++a) {
                    count += x[a]+x[b] == x[c]+x[d] && y[a]+y[b] == y[c]+y[d];
                    count += x[a]+x[c] == x[b]+x[d] && y[a]+y[c] == y[b]+y[d];
                    count += x[a]+x[d] == x[b]+x[c] && y[a]+y[d] == y[b]+y[c];
                }
            }
        }
        h = fold(h, count);
        total += count;
    }
    return fold(h, total);
}
