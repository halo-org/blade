#include "pulsebrackets.h"
#include "pulses.h"

uint64_t pulsebrackets_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    for (unsigned end = 1; end <= n; ++end) {
        unsigned pending = 0, count = 0, longest = 0;
        for (unsigned i = end; i > 0; --i) {
            if (!bits[i-1]) ++pending;
            else if (pending) --pending;
            else break;
            if (!pending) {
                ++count;
                longest = end-i+1;
            }
        }
        h = fold(fold(h, count), longest);
    }
    return h;
}
