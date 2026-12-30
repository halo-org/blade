#include "pairarcs.h"
#include "deal.h"

uint64_t pairarcs_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32], start[16] = {0}, counts[32] = {0}, total = 0;
    h = deal(h, cards, seed, n, reach);
    for (unsigned i = 0; i < n; ++i) {
        unsigned a = cards[i], b = n - 1 - a;
        if (a == b) continue;
        unsigned key = a < b ? a : b;
        if (!start[key]) {
            start[key] = i + 1;
            continue;
        }
        /* Only later openings still unmatched at this end cross this arc. */
        for (unsigned j = 0; j < n/2; ++j) {
            if (start[j] > start[key]) {
                ++counts[start[key]-1];
                ++total;
            }
        }
        start[key] = 0;
    }
    for (unsigned i = 0; i < n; ++i)
        h = fold(h, counts[i]);
    return fold(h, total);
}
