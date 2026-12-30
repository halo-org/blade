#include "tileways.h"

/* Place a tile at the first uncovered cell, either in the same column
   or in the same row of the following column. */
static unsigned cover(uint64_t free_cells) {
    if (!free_cells) return 1;
    unsigned i = 0;
    while (!(free_cells & (UINT64_C(1) << i))) ++i;
    free_cells ^= UINT64_C(1) << i;
    uint64_t across = UINT64_C(1) << (i + 2);
    uint64_t other = UINT64_C(1) << (i ^ 1);
    unsigned ways = free_cells & across ? cover(free_cells ^ across) : 0;
    if (free_cells & other) ways += cover(free_cells ^ other);
    return ways;
}

uint64_t tileways_sample(uint64_t h, unsigned seed, unsigned n, unsigned density) {
    check(seed < 64 && n && n <= 16 && density <= 16, "tiling limits");
    uint64_t blocked = 0;
    for (unsigned i = 0; i < 2*n; ++i)
        if ((17*seed + 11*i + (3*i*i + 7*seed*i + 5)%67)%16 < density)
            blocked |= UINT64_C(1) << i;
    h = fold(h, blocked);
    for (unsigned j = 1; j <= n; ++j) {
        uint64_t cells = (UINT64_C(1) << (2*j)) - 1;
        h = fold(h, cover(cells & ~blocked));
    }
    return h;
}
