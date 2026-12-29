#include "byteorder.h"

/* Return the exact first difference, not just the sign of memcmp. */
static int difference(const uint8_t *a, unsigned n, const uint8_t *b, unsigned m) {
    while (n && m && *a == *b) {
        ++a;
        ++b;
        --n;
        --m;
    }
    return n && m ? (int)*a - *b : (int)n - (int)m;
}

uint64_t byteorder_sample(uint64_t h, unsigned seed, unsigned n, unsigned mask) {
    uint8_t a[127], b[127];
    for (unsigned j = 0; j < n; ++j) a[j] = 17*seed + 37*j;
    a[n/2] = 0;
    memcpy(b, a, n);
    b[seed%n] ^= mask;
    for (unsigned k = 0; k <= n; ++k) {
        h = fold(h, difference(a, n, b, k));
        h = fold(h, difference(a, k, b, n));
        h = fold(h, !memcmp(a, b, k));
        h = fold(h, !memcmp(a+n-k, b+n-k, k));
    }
    return h;
}
