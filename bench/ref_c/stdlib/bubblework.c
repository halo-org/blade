#include "bubblework.h"
#include "deal.h"

uint64_t bubblework_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32], total = 0;
    h = deal(h, cards, seed, n, reach);
    for (unsigned end = n; end; --end) {
        unsigned swaps = 0;
        for (unsigned i = 1; i < end; ++i) {
            if (cards[i-1] > cards[i]) {
                unsigned tmp = cards[i-1];
                cards[i-1] = cards[i];
                cards[i] = tmp;
                ++swaps;
            }
        }
        h = fold(h, swaps);
        total += swaps;
    }
    return fold(h, total);
}
