#include "pulsedistance.h"
#include "pulses.h"

uint64_t pulsedistance_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    /* Compare every unordered pair of packed windows. Low bits are
       the leftmost positions even for the final full-width window. */
    uint64_t signal = 0;
    for (unsigned i = 0; i < n; ++i) signal |= (uint64_t)bits[i] << i;
    for (unsigned len = 1; len <= n; ++len) {
        uint64_t mask = (UINT64_C(1) << len) - 1;
        unsigned count = 0, weight = 0;
        for (unsigned a = 0; a + len <= n; ++a) {
            for (unsigned b = a + 1; b + len <= n; ++b) {
                uint64_t diff = ((signal >> a) ^ (signal >> b)) & mask;
                for (unsigned j = 1; diff; ++j, diff >>= 1) {
                    if (diff & 1) {
                        ++count;
                        weight += j;
                    }
                }
            }
        }
        h = fold(fold(h, count), weight);
    }
    return h;
}
