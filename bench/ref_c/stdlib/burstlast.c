#include "burstlast.h"

uint64_t burstlast_sample(uint64_t h, unsigned seed, unsigned n, unsigned limit) {
    check(seed < 64 && n && n <= 9 && limit && limit <= 29, "burst limits");
    uint32_t a[9], best[512] = {0};
    for (unsigned i = 0; i < n; ++i) {
        a[i] = (17*seed + 19*i + (5*i*i + 7*seed*i + 15)%89)%limit;
        h = fold(h, a[i]);
    }
    /* Each possible removal leads to a numerically smaller set of survivors. */
    for (unsigned live = (1u << n) - 1; live; --live) {
        for (unsigned i = 0; i < n; ++i) {
            if (!(live & (1u << i))) continue;
            unsigned left = 1, right = 1;
            for (unsigned j = 0; j < i; ++j)
                if (live & (1u << j)) left = a[j];
            for (unsigned j = i + 1; j < n; ++j)
                if (live & (1u << j)) { right = a[j]; break; }
            unsigned next = live ^ (1u << i);
            uint32_t score = best[live] + left * a[i] * right;
            if (score > best[next]) best[next] = score;
        }
    }
    unsigned last = 0;
    for (unsigned i = 0; i < n; ++i)
        if (best[1u << i] + a[i] == best[0]) last |= 1u << i;
    return fold(fold(h, best[0]), last);
}
