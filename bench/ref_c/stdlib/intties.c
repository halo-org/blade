#include "intties.h"

/* Track the first and last occurrence of each extreme in one pass. */
uint64_t intties_sample(uint64_t h, unsigned seed, unsigned n, unsigned classes) {
    int64_t data[142];
    for (unsigned i = 0; i < n+15; ++i) {
        unsigned key = (seed*31 + i*37 + i/5)%classes;
        if (!key) data[i] = INT64_MIN;
        else if (key+1 == classes) data[i] = INT64_MAX;
        else data[i] = (int64_t)key - classes/2;
    }
    for (unsigned start = 0; start < 16; ++start) {
        const int64_t *xs = data + start;
        unsigned lo = 0, hi = 0, last_lo = 0, last_hi = 0;
        for (unsigned i = 1; i < n-start%4; ++i) {
            if (xs[i] < xs[lo]) lo = i;
            if (xs[i] > xs[hi]) hi = i;
            if (xs[i] == xs[lo]) last_lo = i;
            if (xs[i] == xs[hi]) last_hi = i;
        }
        h = fold(fold(fold(h, lo), last_lo), xs[lo]);
        h = fold(fold(fold(h, hi), last_hi), xs[hi]);
    }
    return h;
}
