#include "pulsesource.h"
#include "pulses.h"

uint64_t pulsesource_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    uint64_t totals[32] = {0};
    h = pulses(h, bits, seed, n, level);
    for (unsigned i = 0; i < n; ++i) {
        /* Count possible sources by their final bit. An observed zero
           requires two zeros. An observed one allows any other pair. */
        uint64_t dark = 1, lit = 1;
        for (unsigned j = i; j < n; ++j) {
            if (bits[j]) {
                uint64_t old = lit;
                lit += dark;
                dark = old;
            } else {
                lit = 0;
            }
            totals[j-i] += dark + lit;
        }
    }
    for (unsigned i = 0; i < n; ++i) h = fold(h, totals[i]);
    return h;
}
