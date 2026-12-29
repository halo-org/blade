#include "rectcover.h"

/* Add opposite corner signs, then recover coverage by two prefix sums. */
uint64_t rectcover_sample(uint64_t h, unsigned seed, unsigned n, unsigned span) {
    check(seed < 64 && n && n <= 29 && span && span <= 13, "rectangle limits");
    int diff[17][17] = {{0}};
    for (unsigned i = 0; i < n; ++i) {
        unsigned x = (seed + 5*i + i*i + i/16) % 16;
        unsigned y = (3*seed + 7*i + seed*i) % 16;
        unsigned right = x + 1 + (seed + 11*i) % span;
        unsigned bottom = y + 1 + (2*seed + 3*i) % span;
        if (right > 16) right = 16;
        if (bottom > 16) bottom = 16;
        ++diff[y][x];
        ++diff[bottom][right];
        --diff[y][right];
        --diff[bottom][x];
    }
    unsigned area = 0, perimeter = 0;
    for (unsigned y = 0; y < 16; ++y) {
        unsigned mask = 0;
        int row = 0;
        for (unsigned x = 0; x < 16; ++x) {
            row += diff[y][x];
            diff[y][x] = row + (y ? diff[y-1][x] : 0);
            if (!diff[y][x]) continue;
            mask |= 1u << x;
            ++area;
            perimeter += 4;
            if (x && diff[y][x-1]) perimeter -= 2;
            if (y && diff[y-1][x]) perimeter -= 2;
        }
        h = fold(h, mask);
    }
    return fold(fold(h, area), perimeter);
}
