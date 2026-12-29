#include "triads.h"

/* Enumerate each triangle once, crediting all three incident vertices. */
uint64_t triads_sample(uint64_t h, unsigned seed, unsigned n, unsigned density) {
    check(seed < 64 && n && n <= 31 && density <= 17, "triad limits");
    uint8_t edge[31][31] = {{0}};
    unsigned incident[31] = {0}, total = 0;
    for (unsigned i = 0; i < n; ++i) {
        for (unsigned j = i+1; j < n; ++j) {
            unsigned term = (7*i*j + seed*(3*i + 5*j + 1))%101;
            edge[i][j] = edge[j][i] = (13*i + 23*j + term)%17 < density;
        }
    }
    for (unsigned i = 0; i < n; ++i) {
        for (unsigned j = i+1; j < n; ++j) {
            if (!edge[i][j]) continue;
            for (unsigned k = j+1; k < n; ++k) {
                if (!edge[i][k] || !edge[j][k]) continue;
                ++incident[i];
                ++incident[j];
                ++incident[k];
                ++total;
            }
        }
    }
    for (unsigned i = 0; i < n; ++i) {
        unsigned degree = 0, mask = 0;
        for (unsigned j = 0; j < n; ++j) {
            degree += edge[i][j];
            mask |= (unsigned)edge[i][j] << j;
        }
        h = fold(fold(fold(h, mask), degree), incident[i]);
    }
    return fold(h, total);
}
