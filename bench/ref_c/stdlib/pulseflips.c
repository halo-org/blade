#include "pulseflips.h"
#include "pulses.h"

uint64_t pulseflips_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    /* Enumerate candidate intervals using prefix sums. A later bit lies
       outside every earlier choice and retains its original value. */
    unsigned ones[33] = {0};
    unsigned best = 0, ways = 0;
    for (unsigned end = 1; end <= n; ++end) {
        unsigned bit = bits[end-1];
        ones[end] = ones[end-1] + bit;
        best += bit;
        for (unsigned i = 0; i < end; ++i) {
            unsigned lit = ones[i] + (end-i) - (ones[end]-ones[i]);
            if (lit > best || !ways) {
                best = lit;
                ways = 0;
            }
            if (lit == best) ++ways;
        }
        h = fold(fold(h, best), ways);
    }
    return h;
}
