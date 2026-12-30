#include "changebags.h"

struct purse {
    unsigned value[7], best[49], ways[49];
};

/* Nondecreasing coin indices visit each multiset exactly once. */
static void extend(struct purse *p, unsigned n, unsigned coins, unsigned first,
                   unsigned amount, unsigned count) {
    if (count < p->best[amount]) {
        p->best[amount] = count;
        p->ways[amount] = 1;
    } else if (count == p->best[amount]) {
        ++p->ways[amount];
    }
    for (unsigned i = first; i < coins; ++i) {
        unsigned next = amount + p->value[i];
        if (next > n) break;
        extend(p, n, coins, i, next, count + 1);
    }
}

uint64_t changebags_sample(uint64_t h, unsigned seed, unsigned n, unsigned coins) {
    check(seed < 64 && n && n <= 48 && coins && coins <= 7, "change limits");
    struct purse p = {0};
    for (unsigned i = 0; i < coins; ++i) {
        p.value[i] = 3*i + 1 + (seed + (i*i + seed*i)%19)%3;
        h = fold(h, p.value[i]);
    }
    for (unsigned i = 0; i <= n; ++i) p.best[i] = 49;
    extend(&p, n, coins, 0, 0, 0);
    unsigned missing = 0;
    for (unsigned i = 1; i <= n; ++i) {
        h = fold(fold(h, p.best[i]), p.ways[i]);
        if (!p.ways[i]) ++missing;
    }
    return fold(h, missing);
}
