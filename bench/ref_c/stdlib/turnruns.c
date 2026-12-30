#include "turnruns.h"

uint64_t turnruns_sample(uint64_t h, unsigned seed, unsigned n, unsigned levels) {
    check(seed < 64 && n && n <= 13 && levels && levels <= 32, "turn limits");
    unsigned a[13], up[13], down[13], best = 0, turns = 0;
    for (unsigned i = 0; i < n; ++i) {
        a[i] = (7*seed + 13*i + (3*i*i + 11*seed*i + 1)%79)%levels;
        up[i] = down[i] = 1;
        for (unsigned j = 0; j < i; ++j) {
            if (a[j] < a[i] && down[j] >= up[i]) up[i] = down[j] + 1;
            if (a[j] > a[i] && up[j] >= down[i]) down[i] = up[j] + 1;
        }
        unsigned longest = up[i] > down[i] ? up[i] : down[i];
        if (longest > best) {
            best = longest;
            turns |= 1u << i;
        }
        h = fold(fold(h, a[i]), best);
    }
    return fold(h, turns);
}
