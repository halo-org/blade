#include "deckfloor.h"
#include "deal.h"

uint64_t deckfloor_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32], best[32] = {0};
    h = deal(h, cards, seed, n, reach);
    for (unsigned i = 0; i < n; ++i) {
        unsigned floor = cards[i];
        for (unsigned j = i; j < n; ++j) {
            if (cards[j] < floor) floor = cards[j];
            if (floor > best[j-i]) best[j-i] = floor;
        }
    }
    unsigned total = 0;
    for (unsigned i = 0; i < n; ++i) {
        h = fold(h, best[i]);
        total += best[i];
    }
    return fold(h, total);
}
