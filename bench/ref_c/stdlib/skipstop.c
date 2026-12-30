#include "skipstop.h"

uint64_t skipstop_sample(uint64_t h, unsigned seed, unsigned n, unsigned side) {
    check(seed < 64 && n >= 3 && n <= 32 && side && side <= 11, "skipstop limits");
    unsigned x[32], y[32];
    for (unsigned i = 0; i < n; ++i) {
        x[i] = (7*i + 11*seed + (i + 5)*(seed + 3*i + 1)%53)%side;
        y[i] = (13*i + 5*seed + (i + seed + 3)*(i + 2*seed + 7)%61)%side;
        h = fold(fold(h, x[i]), y[i]);
    }
    unsigned full = 0, best = 0, ties = 0;
    /* Omission zero denotes the original route. */
    for (unsigned omit = 0; omit + 1 < n; ++omit) {
        unsigned length = 0, prior = 0;
        for (unsigned j = 1; j < n; ++j) {
            if (j == omit) continue;
            length += x[j] < x[prior] ? x[prior] - x[j] : x[j] - x[prior];
            length += y[j] < y[prior] ? y[prior] - y[j] : y[j] - y[prior];
            prior = j;
        }
        if (!omit) {
            full = length;
            continue;
        }
        check(length <= full, "route grew after skipping a stop");
        unsigned saved = full - length;
        h = fold(h, saved);
        if (saved > best) {
            best = saved;
            ties = 0;
        }
        if (saved == best) ++ties;
    }
    return fold(fold(fold(h, full), best), ties);
}
