#include "treeguests.h"

uint64_t treeguests_sample(uint64_t h, unsigned seed, unsigned n, unsigned span) {
    check(seed < 64 && n && n <= 14 && span && span <= 14, "guest limits");
    unsigned parent[14], weight[14];
    for (unsigned i = 0; i < n; ++i) {
        if (i) {
            unsigned m = i < span ? i : span;
            parent[i] = i - m + seed*(i + 5)*(i + 7)%107%m;
            h = fold(h, parent[i]);
        }
        weight[i] = (13*seed + 17*i + (seed + 3)*i*i%53)%6;
        h = fold(h, weight[i]);
    }
    unsigned best = 0, ways = 0;
    for (unsigned mask = 0; mask < (1u << n); ++mask) {
        unsigned score = 0, i;
        for (i = 0; i < n; ++i) {
            if (!(mask & (1u << i))) continue;
            if (i && (mask & (1u << parent[i]))) break;
            score += weight[i];
        }
        if (i != n) continue;
        if (score > best) {
            best = score;
            ways = 0;
        }
        if (score == best) ++ways;
    }
    return fold(fold(h, best), ways);
}
