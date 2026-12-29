#include "islands.h"

/* Traverse a queue of cell indices, marking each cell when enqueued. */
uint64_t islands_sample(uint64_t h, unsigned seed, unsigned n, unsigned density) {
    check(seed < 64 && n && n <= 8 && density <= 16, "island limits");
    unsigned todo[64], count = 0, largest = 0;
    uint8_t open[64];
    uint64_t land = 0;
    for (unsigned i = 0; i < n*n; ++i) {
        open[i] = (19*i + 11*seed + (i*i + seed*i*5)%97)%16 < density;
        if (open[i]) land |= UINT64_C(1) << i;
    }
    h = fold(h, land);
    for (unsigned i = 0; i < n*n; ++i) {
        if (!open[i]) continue;
        uint64_t region = 0;
        unsigned used = 1;
        todo[0] = i;
        open[i] = 0;
        for (unsigned j = 0; j < used; ++j) {
            unsigned p = todo[j];
            region |= UINT64_C(1) << p;
            unsigned next[] = {p%n ? p-1 : p, p%n+1 < n ? p+1 : p,
                               p >= n ? p-n : p, p+n < n*n ? p+n : p};
            for (unsigned k = 0; k < 4; ++k) {
                if (!open[next[k]]) continue;
                open[next[k]] = 0;
                todo[used++] = next[k];
            }
        }
        h = fold(fold(h, region), used);
        if (largest < used) largest = used;
        ++count;
    }
    return fold(fold(h, count), largest);
}
