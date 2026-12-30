#include "gapjoins.h"
#include "deal.h"

uint64_t gapjoins_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32], empty[32] = {0};
    h = deal(h, cards, seed, n, reach);
    unsigned total = 0;
    for (unsigned i = 0; i < n; ++i) {
        empty[cards[i]] = 1;
        unsigned run = 0, longest = 0;
        for (unsigned j = 0; j < n; ++j) {
            run = empty[j] ? run + 1 : 0;
            if (run > longest)
                longest = run;
        }
        h = fold(h, longest);
        total += longest;
    }
    return fold(h, total);
}
