#include "sortcuts.h"
#include "deal.h"

uint64_t sortcuts_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32], high[32], total = 0;
    h = deal(h, cards, seed, n, reach);
    for (unsigned end = 0; end < n; ++end) {
        unsigned low = cards[end], blocks = 1;
        high[end] = end && high[end-1] > low ? high[end-1] : low;
        /* A legal cut separates a smaller maximum from a larger minimum. */
        for (unsigned i = end; i; --i) {
            blocks += high[i-1] < low;
            if (cards[i-1] < low) low = cards[i-1];
        }
        total += blocks;
        h = fold(h, blocks);
    }
    return fold(h, total);
}
