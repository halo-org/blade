#include "rowcover.h"

/* A maximum matching has the same size as a minimum row and column cover. */
static int augment(unsigned row, unsigned n, const unsigned marks[8],
                   unsigned owner[8], unsigned *seen) {
    for (unsigned x = 0; x < n; ++x) {
        unsigned bit = 1u << x;
        if (!(marks[row] & bit) || (*seen & bit)) continue;
        *seen |= bit;
        if (!owner[x] || augment(owner[x] - 1, n, marks, owner, seen)) {
            owner[x] = row + 1;
            return 1;
        }
    }
    return 0;
}

uint64_t rowcover_sample(uint64_t h, unsigned seed, unsigned n, unsigned density) {
    check(seed < 64 && n && n <= 8 && density <= 16, "cover limits");
    unsigned marks[8] = {0}, owner[8] = {0}, size = 0;
    for (unsigned row = 0; row < n; ++row) {
        for (unsigned x = 0; x < n; ++x) {
            unsigned i = row*n + x;
            if ((13*seed + 17*i + (7*i*i + 3*seed*i + 11)%83)%16 < density)
                marks[row] |= 1u << x;
        }
        unsigned seen = 0;
        size += augment(row, n, marks, owner, &seen);
        h = fold(fold(h, marks[row]), size);
    }
    return h;
}
