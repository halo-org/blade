#include "sightlines.h"
#include "deal.h"

uint64_t sightlines_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32], degree[32] = {0};
    h = deal(h, cards, seed, n, reach);
    unsigned pairs = 0;
    for (unsigned i = 0; i < n; ++i) {
        /* Count new records up to and including the first taller card. */
        unsigned record = 0;
        for (unsigned j = i + 1; j < n; ++j) {
            if (j == i + 1 || cards[j] > record) {
                ++degree[i];
                ++degree[j];
                ++pairs;
                record = cards[j];
            }
            if (cards[j] > cards[i])
                break;
        }
        h = fold(h, degree[i]);
    }
    return fold(h, pairs);
}
