#include "treedists.h"

struct tree {
    unsigned n, length[32][32];
};

static unsigned distances(const struct tree *t, unsigned v, unsigned from, unsigned d) {
    unsigned sum = d;
    for (unsigned i = 0; i < t->n; ++i) {
        unsigned w = t->length[v][i];
        if (i != from && w) sum += distances(t, i, v, d + w);
    }
    return sum;
}

uint64_t treedists_sample(uint64_t h, unsigned seed, unsigned n, unsigned span) {
    check(seed < 64 && n && n <= 32 && span && span <= 32, "tree distance limits");
    struct tree t = {.n = n};
    for (unsigned i = 1; i < n; ++i) {
        unsigned m = i < span ? i : span;
        unsigned p = i - m + seed*(i*i + 3*i + 1)%103%m;
        unsigned w = 1 + (17*seed + 11*i + 5*seed*i)%9;
        t.length[i][p] = t.length[p][i] = w;
        h = fold(fold(h, p), w);
    }
    unsigned total[32], best = UINT32_MAX;
    for (unsigned i = 0; i < n; ++i) {
        total[i] = distances(&t, i, n, 0);
        if (total[i] < best) best = total[i];
        h = fold(h, total[i]);
    }
    unsigned medians = 0;
    for (unsigned i = 0; i < n; ++i)
        if (total[i] == best) medians |= 1u << i;
    return fold(h, medians);
}
