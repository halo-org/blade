#include "pulsemissing.h"
#include "pulses.h"

uint64_t pulsemissing_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    /* Replace each length-k group ending in the new bit. Every
       distinct word of length k-1 can now precede that last bit. */
    uint64_t count[2][34] = {{0}};
    for (unsigned i = 0; i < n; ++i) {
        for (unsigned k = i + 1; k > 1; --k)
            count[bits[i]][k] = count[0][k-1] + count[1][k-1];
        count[bits[i]][1] = 1;
        for (unsigned k = 1; k <= i + 2; ++k) {
            uint64_t all = UINT64_C(1) << k;
            uint64_t seen = count[0][k] + count[1][k];
            if (all > seen) {
                h = fold(fold(h, k), all - seen);
                break;
            }
        }
    }
    return h;
}
