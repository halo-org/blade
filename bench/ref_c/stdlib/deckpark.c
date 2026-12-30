#include "deckpark.h"
#include "deal.h"

uint64_t deckpark_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32], occupied[32] = {0}, longest = 0;
    h = deal(h, cards, seed, n, reach);
    for (unsigned i = 0; i < n; ++i) {
        unsigned slot = (cards[i]*cards[i] + n - 1) % n, wait = 0;
        while (occupied[slot]) {
            slot = (slot + 1) % n;
            ++wait;
        }
        occupied[slot] = 1;
        h = fold(h, wait);
        if (wait > longest) longest = wait;
    }
    return fold(h, longest);
}
