#include "jobpaths.h"

/* Prerequisite IDs are smaller, so their finish times are already known. */
uint64_t jobpaths_sample(uint64_t h, unsigned seed, unsigned n, unsigned span) {
    check(seed < 64 && n >= 2 && n <= 32 && span && span <= 21, "job limits");
    unsigned finished[32], last = 0;
    for (unsigned j = 0; j < n; ++j) {
        unsigned start = 0;
        if (j >= 2) {
            unsigned a = (j/2 + seed) % j;
            unsigned b = (j - 1 + 3*seed) % j;
            start = finished[a] > finished[b] ? finished[a] : finished[b];
        }
        unsigned ticks = 1 + (seed*11 + j*13 + j*j) % span;
        finished[j] = start + ticks;
        if (finished[j] > last) last = finished[j];
        h = fold(fold(h, start), finished[j]);
    }
    return fold(h, last);
}
