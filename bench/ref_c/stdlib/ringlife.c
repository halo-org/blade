#include "ringlife.h"

/* Index the rule by the three bits centered on each cell. */
uint64_t ringlife_sample(uint64_t h, unsigned seed, unsigned n, unsigned rule) {
    check(seed < 64 && n >= 3 && n <= 63 && rule <= 255, "cell limits");
    unsigned cells[63], next[63];
    for (unsigned i = 0; i < n; ++i)
        cells[i] = (3*seed + 17*i + (seed*i + i*i)%79)%11 < 5;
    for (unsigned t = 0; t <= 16; ++t) {
        uint64_t bits = 0;
        unsigned live = 0;
        for (unsigned i = 0; i < n; ++i) {
            bits |= (uint64_t)cells[i] << i;
            live += cells[i];
        }
        h = fold(fold(h, bits), live);
        if (t == 16) break;
        for (unsigned i = 0; i < n; ++i) {
            unsigned l = cells[i ? i - 1 : n - 1], r = cells[(i + 1)%n];
            next[i] = (rule >> (4*l + 2*cells[i] + r)) & 1;
        }
        for (unsigned i = 0; i < n; ++i) cells[i] = next[i];
    }
    return h;
}
