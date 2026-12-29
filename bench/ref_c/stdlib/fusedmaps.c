#include "fusedmaps.h"

/* Materialize the selected scores in input order before reducing them. */
uint64_t fusedmaps_sample(uint64_t h, unsigned seed, unsigned n, unsigned cut) {
    uint64_t scores[129];
    unsigned used = 0;
    for (unsigned i = 0; i < n; ++i) {
        uint8_t x = seed*19 + i*47;
        if (x < cut) scores[used++] = (uint64_t)x*x;
    }
    h = fold(h, used);
    for (unsigned i = 0; i < used; ++i) h = fold(h, scores[i]);
    return h;
}
