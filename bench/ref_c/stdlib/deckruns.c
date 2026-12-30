#include "deckruns.h"
#include "deal.h"

static unsigned passes(const unsigned *cards, unsigned n) {
    unsigned count = 0, want = 0;
    while (want < n) {
        for (unsigned j = 0; j < n; ++j)
            if (cards[j] == want)
                ++want;
        ++count;
    }
    return count;
}

uint64_t deckruns_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32];
    h = deal(h, cards, seed, n, reach);
    unsigned best = passes(cards, n);
    h = fold(h, best);
    for (unsigned i = 1; i < n; ++i) {
        unsigned a = cards[i-1], b = cards[i];
        cards[i-1] = b;
        cards[i] = a;
        unsigned count = passes(cards, n);
        h = fold(h, count);
        if (count < best)
            best = count;
        cards[i-1] = a;
        cards[i] = b;
    }
    return fold(h, best);
}
