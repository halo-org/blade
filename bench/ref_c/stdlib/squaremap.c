#include "squaremap.h"

/* At each filled cell, the smallest square to the right, below or
   diagonally below determines how far this corner can grow. */
uint64_t squaremap_sample(uint64_t h, unsigned seed, unsigned n, unsigned density) {
    check(seed < 64 && n && n <= 8 && density <= 16, "square grid limits");
    unsigned size[9][9] = {{0}}, count[8] = {0};
    uint64_t corners[8] = {0};
    for (unsigned remaining = n*n; remaining; --remaining) {
        unsigned i = remaining - 1, r = i/n, c = i%n;
        if ((13*i + 5*seed + (i*i + 3*seed*i)%101)%16 >= density) continue;
        unsigned limit = size[r][c + 1];
        if (size[r + 1][c] < limit) limit = size[r + 1][c];
        if (size[r + 1][c + 1] < limit) limit = size[r + 1][c + 1];
        size[r][c] = limit + 1;
        for (unsigned k = 0; k <= limit; ++k) {
            corners[k] |= UINT64_C(1) << i;
            ++count[k];
        }
    }
    for (unsigned k = 0; k < n; ++k) h = fold(fold(h, corners[k]), count[k]);
    return h;
}
