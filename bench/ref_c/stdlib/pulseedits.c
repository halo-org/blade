#include "pulseedits.h"
#include "pulses.h"

uint64_t pulseedits_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32], ones = 0, edits = 0, ties = 1;
    h = pulses(h, bits, seed, n, level);
    for (unsigned i = 0; i < n; ++i) {
        /* Either append a one to a previous solution or end with all zeros. */
        ones += bits[i];
        edits += !bits[i];
        if (ones < edits) {
            edits = ones;
            ties = 1;
        } else if (ones == edits) {
            ++ties;
        }
        h = fold(fold(h, edits), ties);
    }
    return h;
}
