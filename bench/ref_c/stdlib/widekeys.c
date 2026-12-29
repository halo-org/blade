#include "widekeys.h"

/* Even buckets grow from zero. Odd buckets descend from UINT64_MAX.
   Visit the two halves in numeric order and remember each first rank. */
uint64_t widekeys_sample(uint64_t h, unsigned seed, uint64_t n, uint64_t bins) {
    unsigned count[256] = {0};
    uint64_t first[256];
    for (unsigned i = 0; i < n; ++i) ++count[(19*seed + 53*i) % bins];
    unsigned pos = 0;
    for (unsigned rank = 0; rank < bins; ++rank) {
        unsigned bucket = rank*2;
        if (bucket >= bins) bucket = (unsigned)(2*(bins-rank)-1);
        uint64_t key = bucket % 2 ? UINT64_MAX-(bucket-1) : bucket;
        first[bucket] = count[bucket] ? pos : n;
        for (unsigned i = 0; i < count[bucket]; ++i) h = fold(h, key);
        pos += count[bucket];
    }
    for (unsigned j = 0; j < 32; ++j) {
        h = fold(h, first[(seed+11*j) % bins]);
        h = fold(h, n);
    }
    return h;
}
