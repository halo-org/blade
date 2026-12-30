#include "pulsebands.h"
#include "pulses.h"

uint64_t pulsebands_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    unsigned count[33] = {0}, span[33] = {0}, total = 0;
    for (unsigned start = 0; start < n; ++start) {
        unsigned ones = 0;
        total += bits[start];
        for (unsigned end = start; end < n; ++end) {
            ones += bits[end];
            ++count[ones];
            span[ones] += end-start+1;
        }
    }
    for (unsigned k = 0; k <= total; ++k) h = fold(fold(h, count[k]), span[k]);
    return h;
}
