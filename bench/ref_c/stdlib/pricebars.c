#include "pricebars.h"

/* Keep decreasing prices on a stack. A new high absorbs the entire
   span carried by each lower or equal quote it removes. */
uint64_t pricebars_sample(uint64_t h, unsigned seed, unsigned n, unsigned levels) {
    check(seed < 64 && n && n <= 64 && levels && levels <= 256, "price limits");
    unsigned price[64], span[64], top = 0, best = 0, first = 0;
    for (unsigned i = 0; i < n; ++i) {
        unsigned x = (13*i + 3*seed + (3*i*i + i*seed)%89)%levels;
        unsigned length = 1;
        while (top && price[top - 1] <= x) length += span[--top];
        price[top] = x;
        span[top++] = length;
        if (length > best) {
            best = length;
            first = i;
        }
        h = fold(fold(h, x), length);
    }
    return fold(fold(h, first), best);
}
