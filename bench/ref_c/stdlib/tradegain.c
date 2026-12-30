#include "tradegain.h"
#include "deal.h"

/* Insertion sort counts one shift per inversion after the exchange. */
static unsigned shifts(const unsigned *cards, unsigned n, unsigned a, unsigned b) {
    unsigned sorted[32], count = 0;
    for (unsigned i = 0; i < n; ++i) {
        unsigned card = cards[i == a ? b : i == b ? a : i];
        unsigned j = i;
        while (j && sorted[j-1] > card) {
            sorted[j] = sorted[j-1];
            --j;
        }
        sorted[j] = card;
        count += i - j;
    }
    return count;
}

uint64_t tradegain_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32];
    h = deal(h, cards, seed, n, reach);
    unsigned initial = shifts(cards, n, 0, 0), best = initial;
    for (unsigned i = 0; i < n; ++i) {
        unsigned low = initial, partner = i;
        for (unsigned j = i + 1; j < n; ++j) {
            unsigned count = shifts(cards, n, i, j);
            if (count < low) {
                low = count;
                partner = j;
            }
        }
        h = fold(fold(h, initial - low), partner);
        if (low < best) best = low;
    }
    return fold(h, best);
}
