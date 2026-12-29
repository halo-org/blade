#include "intersect.h"

/* Membership bits replace both sorts. The running population of right
   keys gives the insertion rank of each distinct left key. */
uint64_t intersect_rows(uint64_t h, unsigned seed, unsigned n, unsigned mod) {
    uint8_t present[251] = {0};
    unsigned m = seed % (n+1);
    for (unsigned i = 0; i < n; ++i) present[(seed+23*i) % mod] |= 1;
    for (unsigned i = 0; i < m; ++i) present[(5*seed+31*i) % mod] |= 2;
    unsigned a = 0, b = 0, overlap = 0;
    for (unsigned key = 0; key < mod; ++key) {
        if (present[key] & 1) {
            ++a;
            h = fold(fold(h, key), b);
            if (present[key] == 3) {
                ++overlap;
                h = fold(h, key);
            }
        }
        if (present[key] & 2) ++b;
    }
    return fold(fold(fold(h, n-a), m-b), overlap);
}
