#include "quadloops.h"

/* Four vertices support three possible undirected cycles. Each uses
   two of the three ways to partition the vertices into disjoint edges. */
uint64_t quadloops_sample(uint64_t h, unsigned seed, unsigned n, unsigned density) {
    check(seed < 64 && n && n <= 15 && density <= 16, "cycle limits");
    unsigned edge[15][15] = {{0}}, degree[15] = {0}, cycles[15] = {0}, total = 0;
    for (unsigned a = 0; a < n; ++a) {
        for (unsigned b = a + 1; b < n; ++b) {
            if ((7*a + 13*b + 11*seed + (a*b + seed*(a + b))%37)%16 < density) {
                edge[a][b] = 1;
                ++degree[a];
                ++degree[b];
            }
        }
    }
    for (unsigned a = 0; a < n; ++a) {
        for (unsigned b = a + 1; b < n; ++b) {
            for (unsigned c = b + 1; c < n; ++c) {
                for (unsigned d = c + 1; d < n; ++d) {
                    unsigned x = edge[a][b] * edge[c][d];
                    unsigned y = edge[a][c] * edge[b][d];
                    unsigned z = edge[a][d] * edge[b][c];
                    unsigned add = x*y + x*z + y*z;
                    total += add;
                    cycles[a] += add;
                    cycles[b] += add;
                    cycles[c] += add;
                    cycles[d] += add;
                }
            }
        }
    }
    for (unsigned v = 0; v < n; ++v) h = fold(fold(h, degree[v]), cycles[v]);
    return fold(h, total);
}
