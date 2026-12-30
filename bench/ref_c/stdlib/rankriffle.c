#include "rankriffle.h"
#include "deal.h"

uint64_t rankriffle_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32], next[32], best = 0;
    h = deal(h, cards, seed, n, reach);
    for (unsigned round = 0; round < n; ++round) {
        unsigned left = 0, right = n/2, score = 0;
        for (unsigned j = 0; j < n; ++j)
            next[j] = j%2 ? cards[left++] : cards[right++];
        for (unsigned j = 0; j < n; ++j) {
            cards[j] = next[j];
            score += (j + 1)*cards[j];
        }
        h = fold(h, score);
        if (score > best) best = score;
    }
    return fold(h, best);
}
