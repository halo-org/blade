#include "pulsevanish.h"
#include "pulses.h"

uint64_t pulsevanish_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32], stack[32];
    h = pulses(h, bits, seed, n, level);
    for (unsigned end = 1; end <= n; ++end) {
        /* Reduce each suffix from the right by erasing equal neighbors. */
        unsigned size = 0, count = 0, longest = 0;
        for (unsigned j = end; j; --j) {
            unsigned bit = bits[j-1];
            if (size && stack[size-1] == bit) --size;
            else stack[size++] = bit;
            if (!size) {
                ++count;
                longest = end-j+1;
            }
        }
        h = fold(fold(h, count), longest);
    }
    return h;
}
