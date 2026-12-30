#include "deckmerge.h"
#include "deal.h"

uint64_t deckmerge_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32], merged[32], total = 0;
    h = deal(h, cards, seed, n, reach);
    for (unsigned width = 1; width <= 16; width *= 2) {
        unsigned comparisons = 0;
        for (unsigned start = 0; start + width < n; start += 2*width) {
            unsigned mid = start + width, end = mid + width;
            if (end > n) end = n;
            unsigned a = start, b = mid, out = start;
            while (a < mid && b < end) {
                ++comparisons;
                merged[out++] = cards[a] < cards[b] ? cards[a++] : cards[b++];
            }
            while (a < mid) merged[out++] = cards[a++];
            while (b < end) merged[out++] = cards[b++];
            for (unsigned i = start; i < end; ++i)
                cards[i] = merged[i];
        }
        h = fold(h, comparisons);
        total += comparisons;
    }
    return fold(h, total);
}
