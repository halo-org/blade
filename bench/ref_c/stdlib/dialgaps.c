#include "dialgaps.h"

/* Walk occupied ticks directly. The last ending tick lies one revolution
   past the first mark, even when all observations fall on that mark. */
uint64_t dialgaps_sample(uint64_t h, unsigned seed, unsigned n, unsigned ticks) {
    check(seed < 64 && n && n <= 64 && ticks && ticks <= 128, "dial limits");
    unsigned char marked[128] = {0};
    unsigned first = ticks;
    for (unsigned i = 0; i < n; ++i) {
        unsigned x = (11*seed + 19*i + (seed*i + 3*i*i)%71)%ticks;
        marked[x] = 1;
        if (x < first) first = x;
        h = fold(h, x);
    }
    unsigned best = 0, start = first, ties = 0, prev = first;
    for (unsigned i = first + 1; i <= first + ticks; ++i) {
        if (!marked[i % ticks]) continue;
        unsigned gap = i - prev;
        h = fold(fold(h, prev), gap);
        if (gap == best) ++ties;
        if (gap > best) {
            best = gap;
            start = prev;
            ties = 1;
        }
        prev = i;
    }
    return fold(fold(fold(h, best), start), ties);
}
