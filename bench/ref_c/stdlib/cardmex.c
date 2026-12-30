#include "cardmex.h"
#include "deal.h"

uint64_t cardmex_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32], sums[32] = {0}, total = 0;
    h = deal(h, cards, seed, n, reach);
    for (unsigned start = 0; start < n; ++start) {
        unsigned seen[33] = {0}, missing = 0;
        for (unsigned i = start; i < n; ++i) {
            seen[cards[i]] = 1;
            while (seen[missing]) ++missing;
            sums[i-start] += missing;
        }
    }
    for (unsigned i = 0; i < n; ++i) {
        h = fold(h, sums[i]);
        total += sums[i];
    }
    return fold(h, total);
}
