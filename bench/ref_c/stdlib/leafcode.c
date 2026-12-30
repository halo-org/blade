#include "leafcode.h"

uint64_t leafcode_sample(uint64_t h, unsigned seed, unsigned n, unsigned span) {
    check(seed < 64 && n >= 2 && n <= 31 && span && span <= 31, "leaf code limits");
    unsigned char edge[31][31] = {{0}};
    for (unsigned i = 1; i < n; ++i) {
        unsigned m = i < span ? i : span;
        unsigned p = i - m + seed*(i*i + 7*i + 11)%97%m;
        unsigned a = (seed + i)%n, b = (seed + p)%n;
        edge[a][b] = edge[b][a] = 1;
        h = fold(fold(h, a), b);
    }
    for (unsigned left = n; left > 2; --left) {
        unsigned leaf, neighbor = 0;
        for (leaf = 0; leaf < n; ++leaf) {
            unsigned degree = 0;
            for (unsigned i = 0; i < n; ++i) {
                if (!edge[leaf][i]) continue;
                neighbor = i;
                ++degree;
            }
            if (degree == 1) break;
        }
        check(leaf < n, "missing leaf");
        edge[leaf][neighbor] = edge[neighbor][leaf] = 0;
        h = fold(h, neighbor);
    }
    for (unsigned i = 0; i < n; ++i)
        for (unsigned j = i + 1; j < n; ++j)
            if (edge[i][j]) return fold(fold(h, i), j);
    check(0, "missing final edge");
    return 0;
}
