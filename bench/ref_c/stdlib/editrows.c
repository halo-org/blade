#include "editrows.h"

/* Keep all prefix distances and fill the table by columns. A matching
   pair of final bytes costs nothing and can always be taken together. */
uint64_t editrows_sample(uint64_t h, unsigned seed, unsigned n, unsigned kinds) {
    check(seed < 64 && n && n <= 32 && kinds && kinds <= 256, "edit limits");
    unsigned a[32], b[32], cost[33][33];
    for (unsigned i = 0; i < n; ++i) {
        a[i] = (7*i + 11*seed + (5*i*i + seed*i)%47)%kinds;
        b[i] = (13*i + 3*seed + 1 + (i*i + 3*i*seed)%59)%kinds;
        h = fold(fold(h, a[i]), b[i]);
    }
    for (unsigned i = 0; i <= n; ++i) cost[i][0] = i;
    for (unsigned j = 1; j <= n; ++j) {
        cost[0][j] = j;
        for (unsigned i = 1; i <= n; ++i) {
            unsigned best = cost[i - 1][j - 1];
            if (a[i - 1] != b[j - 1]) {
                if (cost[i][j - 1] < best) best = cost[i][j - 1];
                if (cost[i - 1][j] < best) best = cost[i - 1][j];
                ++best;
            }
            cost[i][j] = best;
        }
    }
    for (unsigned i = 1; i <= n; ++i) {
        unsigned first = 0;
        for (unsigned j = 1; j <= n; ++j)
            if (cost[i][j] < cost[i][first]) first = j;
        h = fold(fold(fold(h, cost[i][n]), first), cost[i][first]);
    }
    return h;
}
