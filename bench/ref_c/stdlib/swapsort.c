#include "swapsort.h"
#include "deal.h"
#include <string.h>

/* Each exchange puts one card in its final position. */
static unsigned exchanges(const unsigned *cards, unsigned n) {
    unsigned work[32], count = 0;
    memcpy(work, cards, n * sizeof *work);
    for (unsigned i = 0; i < n; ++i) {
        while (work[i] != i) {
            unsigned rank = work[i];
            work[i] = work[rank];
            work[rank] = rank;
            ++count;
        }
    }
    return count;
}

uint64_t swapsort_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32];
    h = deal(h, cards, seed, n, reach);
    unsigned least = exchanges(cards, n), best = 0;
    h = fold(h, least);
    for (unsigned i = 1; i < n; ++i) {
        unsigned a = cards[i-1], b = cards[i];
        cards[i-1] = b;
        cards[i] = a;
        unsigned cost = exchanges(cards, n);
        cards[i-1] = a;
        cards[i] = b;
        h = fold(h, cost);
        if (cost < least) {
            least = cost;
            best = i;
        }
    }
    return fold(fold(h, least), best);
}
