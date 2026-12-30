#include "rangetree.h"
#include "deal.h"

/* The maximum splits the interval into its two subtrees. */
static void split(const unsigned *cards, unsigned lo, unsigned hi, unsigned level,
                  unsigned *depth) {
    if (lo == hi) return;
    unsigned root = lo;
    for (unsigned i = lo+1; i < hi; ++i)
        if (cards[i] > cards[root]) root = i;
    depth[root] = level;
    split(cards, lo, root, level+1, depth);
    split(cards, root+1, hi, level+1, depth);
}

uint64_t rangetree_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32], depth[32], deepest = 0;
    h = deal(h, cards, seed, n, reach);
    split(cards, 0, n, 0, depth);
    for (unsigned i = 0; i < n; ++i) {
        h = fold(h, depth[i]);
        if (depth[i] > depth[deepest]) deepest = i;
    }
    return fold(fold(h, depth[deepest]), deepest);
}
