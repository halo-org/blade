#include "seamcost.h"

/* Enumerate each seam from its top cell. Only completed paths update
   the minima, so there is no table of best partial paths. */
static void visit(const unsigned *grid, unsigned n, unsigned x, unsigned y,
                  unsigned sum, unsigned *bottom) {
    sum += grid[y*n + x];
    if (y + 1 == n) {
        if (sum < bottom[x]) bottom[x] = sum;
        return;
    }
    if (x) visit(grid, n, x - 1, y + 1, sum, bottom);
    visit(grid, n, x, y + 1, sum, bottom);
    if (x + 1 < n) visit(grid, n, x + 1, y + 1, sum, bottom);
}

uint64_t seamcost_sample(uint64_t h, unsigned seed, unsigned n, unsigned levels) {
    check(seed < 64 && n && n <= 8 && levels && levels <= 29, "seam limits");
    unsigned grid[64], bottom[8], best = 0;
    for (unsigned i = 0; i < n*n; ++i) {
        unsigned z = 17*seed + 3*i + (13*i*i + seed*i + 31)%107;
        grid[i] = z%levels;
        h = fold(h, grid[i]);
    }
    for (unsigned x = 0; x < n; ++x) bottom[x] = n*levels;
    for (unsigned x = 0; x < n; ++x) visit(grid, n, x, 0, 0, bottom);
    for (unsigned x = 0; x < n; ++x) {
        h = fold(h, bottom[x]);
        if (bottom[x] < bottom[best]) best = x;
    }
    return fold(fold(h, best), bottom[best]);
}
