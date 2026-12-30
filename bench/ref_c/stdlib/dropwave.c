#include "dropwave.h"
#include "deal.h"

uint64_t dropwave_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32], alive[32], dropped[32] = {0}, rounds = 0;
    h = deal(h, cards, seed, n, reach);
    for (unsigned i = 0; i < n; ++i)
        alive[i] = i;
    unsigned size = n;
    for (;;) {
        unsigned keep = 1, prior = alive[0];
        for (unsigned i = 1; i < size; ++i) {
            unsigned slot = alive[i];
            if (cards[slot] < cards[prior]) dropped[slot] = rounds + 1;
            else alive[keep++] = slot;
            prior = slot;
        }
        if (keep == size) break;
        size = keep;
        ++rounds;
    }
    for (unsigned i = 0; i < n; ++i)
        h = fold(h, dropped[i]);
    return fold(h, rounds);
}
