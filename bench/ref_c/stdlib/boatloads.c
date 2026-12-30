#include "boatloads.h"

uint64_t boatloads_sample(uint64_t h, unsigned seed, unsigned n, unsigned limit) {
    check(seed < 64 && n && n <= 48 && limit && limit <= 64, "boat limits");
    unsigned count[65] = {0};
    for (unsigned i = 0; i < n; ++i) {
        unsigned w = 1 + (11*seed + 13*i + (7*i*i + 3*seed*i + 9)%103)%limit;
        ++count[w];
        h = fold(h, w);
    }
    /* Passengers heavier than half the limit need distinct partners.
       Their partner sets are nested. The greatest shortfall at any
       threshold is the number forced to travel alone. */
    unsigned heavy = 0, light = 0, alone = 0;
    for (unsigned i = 0; i < (limit + 1)/2; ++i) {
        heavy += count[limit - i];
        light += count[i];
        if (heavy > light + alone) alone = heavy - light;
    }
    return fold(h, (n + alone + 1)/2);
}
