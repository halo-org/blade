#include "onebreak.h"

uint64_t onebreak_sample(uint64_t h, unsigned seed, unsigned n, unsigned density) {
    check(seed < 64 && n && n <= 64 && density <= 16, "transition limits");
    unsigned ones[65] = {0};
    for (unsigned i = 0; i < n; ++i) {
        unsigned bit = (5*i + 17*seed + (13*i*i + seed*i + 3)%83)%16 < density;
        ones[i + 1] = ones[i] + bit;
        unsigned best = n + 1, ties = 0;
        for (unsigned cut = 0; cut <= i + 1; ++cut) {
            unsigned zeros = i + 1 - cut - (ones[i + 1] - ones[cut]);
            unsigned flips = ones[cut] + zeros;
            if (flips < best) { best = flips; ties = 0; }
            if (flips == best) ++ties;
        }
        h = fold(fold(fold(h, bit), best), ties);
    }
    return h;
}
