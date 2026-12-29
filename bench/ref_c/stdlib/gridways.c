#include "gridways.h"

/* Every visit represents a different sequence of right and down steps. */
static void visit(unsigned i, unsigned n, uint64_t walls, unsigned ways[64]) {
    if ((walls >> i) & 1) return;
    ++ways[i];
    if (i % n + 1 < n) visit(i + 1, n, walls, ways);
    if (i + n < n*n) visit(i + n, n, walls, ways);
}

uint64_t gridways_sample(uint64_t h, unsigned seed, unsigned n, unsigned density) {
    check(seed < 64 && n && n <= 8 && density <= 16, "grid limits");
    unsigned ways[64] = {0};
    uint64_t walls = 0;
    for (unsigned i = 1; i + 1 < n*n; ++i) {
        unsigned x = 7*i + 13*seed + (i*i + 5*seed*i)%103;
        if (x%16 < density) walls |= UINT64_C(1) << i;
    }
    visit(0, n, walls, ways);
    h = fold(h, walls);
    for (unsigned i = 0; i < n*n; ++i) h = fold(h, ways[i]);
    return h;
}
