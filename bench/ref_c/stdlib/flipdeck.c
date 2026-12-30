#include "flipdeck.h"
#include "deal.h"

static void flip(unsigned *cards, unsigned size) {
    for (unsigned i = 0; i < size/2; ++i) {
        unsigned j = size - 1 - i;
        unsigned tmp = cards[i];
        cards[i] = cards[j];
        cards[j] = tmp;
    }
}

uint64_t flipdeck_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32];
    h = deal(h, cards, seed, n, reach);
    unsigned flips = 0;
    for (unsigned size = n; size > 1; --size) {
        unsigned top = 0;
        for (unsigned i = 1; i < size; ++i)
            if (cards[i] > cards[top])
                top = i;
        unsigned first = 0, second = 0;
        if (top != size - 1) {
            if (top) {
                first = top + 1;
                flip(cards, first);
                ++flips;
            }
            second = size;
            flip(cards, second);
            ++flips;
        }
        h = fold(fold(h, first), second);
    }
    return fold(h, flips);
}
