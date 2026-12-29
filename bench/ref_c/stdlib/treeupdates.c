#include "treeupdates.h"

static uint64_t entry(uint64_t h, uint64_t key, uint64_t value) {
    return fold(fold(fold(h, 1), key), value);
}

/* A dense value array models the keys 0, 3, ..., 3*(n-1). A search
   inside a gap therefore has either one known successor or no result. */
uint64_t treeupdates_sample(uint64_t h, unsigned seed, uint64_t n, uint64_t edits) {
    uint64_t values[128] = {0};
    for (unsigned i = 0; i < n; ++i) values[i] = 3*i+1;
    for (unsigned i = 0; i < edits; ++i) {
        size_t pos = (seed + i*11) % n;
        h = entry(h, 3*pos, values[pos]);
        values[pos] = UINT64_MAX - (seed*64+i);
        h = entry(h, 3*pos, values[pos]);
        if (pos+1 < n) h = entry(h, 3*(pos+1), values[pos+1]);
        else h = fold(fold(fold(h, 0), 0), 0);
    }
    int fits = n < 128;
    h = fold(fold(h, fits), n + fits);
    h = entry(h, 0, values[0]);
    return fits ? entry(h, UINT64_MAX, seed) : entry(h, 3*(n-1), values[n-1]);
}
