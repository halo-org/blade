#include "rollcost.h"
#include "deal.h"

uint64_t rollcost_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32];
    h = deal(h, cards, seed, n, reach);

    /* Positions i < j appear in reverse order exactly when the new
       start lies in (i, j]. Mark both ends of that interval. */
    int change[33] = {0}, cost = 0;
    for (unsigned j = 1; j < n; ++j) {
        for (unsigned i = 0; i < j; ++i) {
            int inverted = cards[i] > cards[j];
            cost += inverted;
            change[i+1] += inverted ? -1 : 1;
            change[j+1] += inverted ? 1 : -1;
        }
    }
    int least = cost;
    unsigned shift = 0;
    for (unsigned i = 0; i < n; ++i) {
        cost += change[i];
        h = fold(h, cost);
        if (cost < least) {
            least = cost;
            shift = i;
        }
    }
    return fold(fold(h, least), shift);
}
