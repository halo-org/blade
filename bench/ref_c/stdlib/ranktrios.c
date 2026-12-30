#include "ranktrios.h"
#include "deal.h"

uint64_t ranktrios_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32], counts[6] = {0}, used = 0;
    h = deal(h, cards, seed, n, reach);
    for (unsigned i = 0; i < n; ++i) {
        for (unsigned j = i+1; j < n; ++j) {
            for (unsigned k = j+1; k < n; ++k) {
                /* Lexicographic order: the first rank selects a pair,
                   the last two ranks decide which member. */
                unsigned first = (cards[i] > cards[j]) + (cards[i] > cards[k]);
                ++counts[2*first + (cards[j] > cards[k])];
            }
        }
    }
    for (unsigned i = 0; i < 6; ++i) {
        h = fold(h, counts[i]);
        used += counts[i] != 0;
    }
    return fold(h, used);
}
