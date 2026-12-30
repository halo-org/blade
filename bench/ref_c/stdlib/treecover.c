#include "treecover.h"

uint64_t treecover_sample(uint64_t h, unsigned seed, unsigned n, unsigned span) {
    check(seed < 64 && n && n <= 14 && span && span <= 14, "tree camera limits");
    unsigned view[14];
    for (unsigned i = 0; i < n; ++i) view[i] = 1u << i;
    for (unsigned i = 1; i < n; ++i) {
        unsigned m = i < span ? i : span;
        unsigned p = i - m + seed*(i + 3)*(i + 9)%127%m;
        view[p] |= 1u << i;
        view[i] |= 1u << p;
        h = fold(h, p);
    }
    unsigned full = (1u << n) - 1, best = n;
    for (unsigned mask = 1; mask <= full; ++mask) {
        unsigned covered = 0, count = 0;
        for (unsigned i = 0; i < n; ++i) {
            if (!(mask & (1u << i))) continue;
            covered |= view[i];
            if (++count >= best) break;
        }
        if (covered == full && count < best) best = count;
    }
    return fold(h, best);
}
