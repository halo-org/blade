#include "wirecost.h"

/* Process edges in weight order using one bucket per possible
   distance. A zero link terminates a bucket. */
uint64_t wirecost_sample(uint64_t h, unsigned seed, unsigned n, unsigned span) {
    check(seed < 64 && n && n <= 16 && span && span <= 32, "wire limits");
    unsigned x[16], y[16], group[16], first[63] = {0};
    struct edge { unsigned a, b, next; } edges[121];
    unsigned used = 0;
    for (unsigned i = 0; i < n; ++i) {
        group[i] = i;
        x[i] = (13*i + 19*seed + (i*i + 3*seed*i)%71)%span;
        y[i] = (7*i + 31*seed + (3*i*i + seed*i)%103)%span;
        h = fold(fold(h, x[i]), y[i]);
        for (unsigned j = 0; j < i; ++j) {
            unsigned dx = x[i] > x[j] ? x[i] - x[j] : x[j] - x[i];
            unsigned dy = y[i] > y[j] ? y[i] - y[j] : y[j] - y[i];
            edges[++used] = (struct edge){i, j, first[dx + dy]};
            first[dx + dy] = used;
        }
    }
    unsigned joins = 0, total = 0;
    for (unsigned d = 0; d < 63 && joins + 1 < n; ++d) {
        for (unsigned e = first[d]; e; e = edges[e].next) {
            unsigned a = group[edges[e].a], b = group[edges[e].b];
            if (a == b) continue;
            for (unsigned k = 0; k < n; ++k)
                if (group[k] == b) group[k] = a;
            h = fold(h, d);
            total += d;
            ++joins;
        }
    }
    check(joins + 1 == n, "wire connectivity");
    return fold(h, total);
}
