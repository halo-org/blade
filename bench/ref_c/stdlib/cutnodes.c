#include "cutnodes.h"

static unsigned components(const unsigned *adj, unsigned n, unsigned removed) {
    unsigned label[11], count = n - (removed < n);
    for (unsigned i = 0; i < n; ++i) label[i] = i;
    for (unsigned i = 0; i < n; ++i) {
        if (i == removed) continue;
        for (unsigned j = i + 1; j < n; ++j) {
            if (j == removed || !(adj[i] & (1u << j))) continue;
            if (label[i] == label[j]) continue;
            unsigned old = label[j];
            for (unsigned k = 0; k < n; ++k)
                if (label[k] == old) label[k] = label[i];
            --count;
        }
    }
    return count;
}

uint64_t cutnodes_sample(uint64_t h, unsigned seed, unsigned n, unsigned density) {
    check(seed < 64 && n && n <= 11 && density <= 16, "cut vertex limits");
    unsigned adj[11] = {0};
    for (unsigned i = 0; i < n; ++i) {
        for (unsigned j = i + 1; j < n; ++j) {
            unsigned mix = (3*i*j + 5*seed*i + 9*seed*j + 1)%97;
            if ((7*seed + 11*i + 13*j + mix)%16 < density) {
                adj[i] |= 1u << j;
                adj[j] |= 1u << i;
            }
        }
        h = fold(h, adj[i]);
    }
    unsigned baseline = components(adj, n, n), cuts = 0;
    h = fold(h, baseline);
    for (unsigned i = 0; i < n; ++i) {
        unsigned count = components(adj, n, i);
        if (count > baseline) cuts |= 1u << i;
        h = fold(h, count);
    }
    return fold(h, cuts);
}
