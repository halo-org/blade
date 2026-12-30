#include "nextkeys.h"

/* Build a histogram of the suffix from right to left. At the first
   position that can increase, spend the smallest larger symbol and
   write the remaining suffix in ascending order. */
uint64_t nextkeys_sample(uint64_t h, unsigned seed, unsigned n, unsigned kinds) {
    check(seed < 64 && n && n <= 32 && kinds && kinds <= 32, "permutation limits");
    unsigned key[32];
    for (unsigned i = 0; i < n; ++i) {
        key[i] = (5*i + 17*seed + (3*i*i + seed*i + 7)%83)%kinds;
        h = fold(h, key[i]);
    }
    for (unsigned step = 0; step < 8; ++step) {
        unsigned count[32] = {0}, pos = n;
        while (pos) {
            unsigned x = key[--pos], y = x + 1;
            ++count[x];
            while (y < kinds && !count[y]) ++y;
            if (y < kinds) {
                key[pos++] = y;
                --count[y];
                break;
            }
        }
        for (unsigned x = 0; x < kinds; ++x)
            for (unsigned j = 0; j < count[x]; ++j) key[pos++] = x;
        for (unsigned i = 0; i < n; ++i) h = fold(h, key[i]);
    }
    return h;
}
