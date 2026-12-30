#include "pulseindex.h"
#include "pulses.h"

uint64_t pulseindex_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    uint64_t smaller[33] = {0}, larger[33] = {0};
    unsigned ones = 0;
    for (unsigned i = 0; i < n; ++i) {
        /* Append either bit to every strictly smaller or larger word.
           Only the equal word can split into a new comparison class. */
        for (unsigned k = i+1; k; --k) {
            smaller[k] += smaller[k-1];
            larger[k] += larger[k-1];
        }
        if (bits[i]) {
            ++smaller[ones];
            ++ones;
        } else {
            ++larger[ones+1];
        }
        h = fold(fold(h, smaller[ones]), 1+smaller[ones]+larger[ones]);
    }
    return h;
}
