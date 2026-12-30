#include "rankfold.h"
#include "deal.h"

uint64_t rankfold_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32], best = 0, length = 0;
    h = deal(h, cards, seed, n, reach);
    for (unsigned width = 1; width <= n; ++width) {
        unsigned cost = 0;
        for (unsigned i = 0; i < n; ++i) {
            unsigned rank = cards[i < width ? width-1-i : i];
            cost += i > rank ? i-rank : rank-i;
        }
        h = fold(h, cost);
        if (width == 1 || cost < best) {
            length = width;
            best = cost;
        }
    }
    return fold(h, length);
}
