#include "ringpicks.h"

/* Enumerate nonadjacent subsets once, skipping the last seat if the
   first is taken. Each subset is valid for every seat it leaves empty. */
static void subsets(const unsigned *reward, unsigned n, unsigned seat,
                    unsigned mask, unsigned sum, unsigned *score) {
    if (seat >= n) {
        for (unsigned i = 0; i < n; ++i)
            if (!(mask & (1u << i)) && sum > score[i]) score[i] = sum;
        return;
    }
    subsets(reward, n, seat + 1, mask, sum, score);
    if (seat + 1 < n || !(mask & 1))
        subsets(reward, n, seat + 2, mask | (1u << seat), sum + reward[seat], score);
}

uint64_t ringpicks_sample(uint64_t h, unsigned seed, unsigned n, unsigned levels) {
    check(seed < 64 && n >= 3 && n <= 14 && levels && levels <= 31, "ring limits");
    unsigned reward[14], score[14] = {0}, gap = 0;
    for (unsigned i = 0; i < n; ++i) {
        unsigned x = 5*seed + 17*i + (7*i*i + 3*seed*i + 11)%113;
        reward[i] = x%levels;
        h = fold(h, reward[i]);
    }
    subsets(reward, n, 0, 0, 0, score);
    for (unsigned i = 0; i < n; ++i) {
        h = fold(h, score[i]);
        if (score[i] > score[gap]) gap = i;
    }
    return fold(fold(h, gap), score[gap]);
}
