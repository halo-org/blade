#include "minkeys.h"

/* A mismatch after a common prefix rules out the losing start and
   the next prefix-length starts. Ties keep the first rotation. */
uint64_t minkeys_sample(uint64_t h, unsigned seed, unsigned n, unsigned radix) {
    check(seed < 64 && n && n <= 63 && radix >= 2 && radix <= 256, "rotation limits");
    uint8_t word[63];
    for (unsigned k = 0; k < n; ++k) {
        unsigned p = seed % 4 ? k : k % 3;
        word[k] = (17*seed + 7*p + p*p + (p*seed)%37) % radix;
    }
    unsigned i = 0, j = 1, matched = 0;
    while (i < n && j < n && matched < n) {
        unsigned a = word[(i + matched) % n], b = word[(j + matched) % n];
        if (a == b) {
            ++matched;
            continue;
        }
        if (a > b) {
            i += matched + 1;
            if (i == j) ++i;
        } else {
            j += matched + 1;
            if (j == i) ++j;
        }
        matched = 0;
    }
    unsigned first = i < j ? i : j;
    h = fold(h, first);
    for (unsigned k = 0; k < n; ++k) h = fold(h, word[(first + k) % n]);
    return h;
}
