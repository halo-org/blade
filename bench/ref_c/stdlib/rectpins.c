#include "rectpins.h"

/* Choose opposite corners and test the two remaining corners directly. */
uint64_t rectpins_sample(uint64_t h, unsigned seed, unsigned n, unsigned density) {
    check(seed < 64 && n && n <= 8 && density <= 16, "pin limits");
    unsigned marks[8][8], rectangles[8] = {0}, squares[8] = {0};
    for (unsigned y = 0; y < n; ++y) {
        unsigned row = 0;
        for (unsigned x = 0; x < n; ++x) {
            unsigned i = y*n + x;
            marks[y][x] = (13*seed + 17*i + (7*i*i + 3*seed*i + 11)%83)%16 < density;
            row |= marks[y][x] << x;
        }
        h = fold(h, row);
    }
    for (unsigned a = 0; a < n*n; ++a) {
        unsigned y = a/n, x = a%n;
        if (!marks[y][x]) continue;
        for (unsigned v = y + 1; v < n; ++v)
            for (unsigned u = x + 1; u < n; ++u)
                if (marks[y][u] && marks[v][x] && marks[v][u]) {
                    ++rectangles[v-y];
                    squares[v-y] += u-x == v-y;
                }
    }
    for (unsigned k = 1; k < n; ++k)
        h = fold(fold(h, rectangles[k]), squares[k]);
    return h;
}
