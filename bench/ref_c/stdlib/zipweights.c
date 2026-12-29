#include "zipweights.h"

/* Accumulate the complete products in one pass. Compute the two parts
   of the shifted product separately and combine them modulo 2^64. */
uint64_t zipweights_sample(uint64_t h, unsigned seed, unsigned n, unsigned lag) {
    uint8_t data[160];
    uint64_t weights[129];
    for (unsigned i = 0; i < n+lag; ++i) {
        data[i] = seed*13 + i*37 + i/8;
        h = fold(h, data[i]);
    }
    for (unsigned i = 0; i < n; ++i)
        weights[i] = UINT64_MAX - (seed+i)*UINT64_C(0x9e3779b97f4a7c15);
    uint64_t a = 0, b = 0;
    for (unsigned i = 0; i < n; ++i) {
        a += data[i]*weights[i];
        b += data[i+lag]*weights[i];
    }
    unsigned split = seed%(n+1);
    uint64_t left = 0, right = 0;
    for (unsigned i = 0; i < split; ++i) left += weights[i]*data[lag+i];
    for (unsigned i = split; i < n; ++i) right += weights[i]*data[lag+i];
    check(left + right == b, "split product");
    return fold(fold(fold(fold(h, a), b), split), left);
}
