#include "deckends.h"
#include "deal.h"

uint64_t deckends_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32], keep[32] = {0};
    h = deal(h, cards, seed, n, reach);
    /* Try every first untouched rank. Record how many consecutive
       ranks we can keep when the last one is the highest retained. */
    for (unsigned first = 0; first < n; ++first) {
        unsigned next = first;
        for (unsigned i = 0; i < n; ++i) {
            if (cards[i] != next) continue;
            unsigned length = next - first + 1;
            if (length > keep[next]) keep[next] = length;
            ++next;
        }
    }
    unsigned longest = 0, total = 0;
    for (unsigned rank = 0; rank < n; ++rank) {
        if (keep[rank] > longest) longest = keep[rank];
        unsigned moves = rank + 1 - longest;
        h = fold(h, moves);
        total += moves;
    }
    return fold(h, total);
}
