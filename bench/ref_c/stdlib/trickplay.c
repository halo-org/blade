#include "trickplay.h"
#include "deal.h"

uint64_t trickplay_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32], hand[16], count = n/2, wins = 0;
    h = deal(h, cards, seed, n, reach);
    for (unsigned i = 0; i < count; ++i) {
        unsigned j = i;
        while (j && hand[j-1] > cards[i]) {
            hand[j] = hand[j-1];
            --j;
        }
        hand[j] = cards[i];
    }
    while (count) {
        unsigned target = cards[n-count], pos = 0;
        while (pos < count && hand[pos] < target) ++pos;
        if (pos == count) pos = 0;
        else ++wins;
        h = fold(h, hand[pos]);
        --count;
        for (unsigned j = pos; j < count; ++j)
            hand[j] = hand[j+1];
    }
    return fold(h, wins);
}
