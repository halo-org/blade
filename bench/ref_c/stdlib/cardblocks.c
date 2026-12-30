#include "cardblocks.h"
#include "deal.h"

uint64_t cardblocks_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32];
    h = deal(h, cards, seed, n, reach);
    unsigned total = 0;
    for (unsigned size = 2; size <= n; ++size) {
        unsigned count = 0;
        for (unsigned i = 0; i + size <= n; ++i) {
            uint64_t ranks = 0;
            for (unsigned j = i; j < i + size; ++j)
                ranks |= UINT64_C(1) << cards[j];
            /* Drop trailing zeros and check for a single run of ones. */
            while (!(ranks & 1))
                ranks >>= 1;
            count += ranks == (UINT64_C(1) << size) - 1;
        }
        h = fold(h, count);
        total += count;
    }
    return fold(h, total);
}
