#include "stockfees.h"

/* After a profitable sale, use the sale price as the new break-even
   point. A further rise then adds to this trade without a second fee. */
uint64_t stockfees_sample(uint64_t h, unsigned seed, unsigned n, unsigned fee) {
    check(seed < 64 && n && n <= 64 && fee <= 63, "trading limits");
    unsigned basis = 128, profit = 0, last = 0;
    for (unsigned i = 0; i < n; ++i) {
        unsigned price = (17*i + 7*seed + (3*i*i + 11*seed*i + 5)%101)%64;
        if (price + fee < basis) basis = price + fee;
        if (price > basis) {
            profit += price - basis;
            basis = price;
            last = i;
        }
        h = fold(fold(h, price), profit);
    }
    return fold(h, last);
}
