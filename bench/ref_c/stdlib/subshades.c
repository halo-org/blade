#include "subshades.h"

uint64_t subshades_sample(uint64_t h, unsigned seed, unsigned n, unsigned palette) {
    check(seed < 64 && n && n <= 48 && palette && palette <= 32, "subtree color limits");
    unsigned parent[48], freq[48][32] = {{0}};
    for (unsigned i = 0; i < n; ++i) {
        if (i) {
            parent[i] = seed*(i + 2)*(i + 5)%113%i;
            h = fold(h, parent[i]);
        }
        unsigned color = (7*seed + 13*i + (seed + 1)*i*i%83)%palette;
        h = fold(h, color);
        for (unsigned v = i; ; v = parent[v]) {
            ++freq[v][color];
            if (!v) break;
        }
    }
    for (unsigned i = 0; i < n; ++i) {
        unsigned distinct = 0, unique = 0;
        for (unsigned c = 0; c < palette; ++c) {
            distinct += freq[i][c] > 0;
            unique += freq[i][c] == 1;
        }
        h = fold(fold(h, distinct), unique);
    }
    return h;
}
