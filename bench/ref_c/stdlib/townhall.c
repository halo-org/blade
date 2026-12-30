#include "townhall.h"

/* Compare the total walking distance at every possible meeting place. */
uint64_t townhall_sample(uint64_t h, unsigned seed, unsigned n, unsigned span) {
    check(seed < 64 && n && n <= 24 && span && span <= 16, "town limits");
    int x[24], y[24];
    for (unsigned i = 0; i < n; ++i) {
        x[i] = (17*seed + 7*i + (seed+3)*(i+2)*(i+5))%251%span;
        y[i] = (23*seed + 13*i + (seed+7)*(i+1)*(i+9))%241%span;
        h = fold(h, 16*x[i] + y[i]);
    }
    unsigned best = 24*30 + 1, first = 0, ties = 0;
    for (int u = 0; u < (int)span; ++u) {
        for (int v = 0; v < (int)span; ++v) {
            unsigned cost = 0;
            for (unsigned i = 0; i < n; ++i)
                cost += abs(x[i] - u) + abs(y[i] - v);
            if (cost < best) {
                best = cost;
                first = 16*u + v;
                ties = 0;
            }
            ties += cost == best;
        }
    }
    return fold(fold(fold(h, best), first), ties);
}
