#include "stackdeal.h"
#include "deal.h"

/* The maximum empties the stack to its left and leaves it empty
   above itself for the right subdeck. It comes out last. */
static void release(const unsigned *cards, unsigned n, unsigned *out) {
    if (!n) return;
    unsigned peak = 0;
    for (unsigned i = 1; i < n; ++i)
        if (cards[i] > cards[peak]) peak = i;
    release(cards, peak, out);
    release(cards + peak + 1, n - peak - 1, out + peak);
    out[n-1] = cards[peak];
}

uint64_t stackdeal_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32], out[32], fixed = 0;
    h = deal(h, cards, seed, n, reach);
    release(cards, n, out);
    for (unsigned i = 0; i < n; ++i) {
        h = fold(h, out[i]);
        fixed += out[i] == i;
    }
    return fold(h, fixed);
}
