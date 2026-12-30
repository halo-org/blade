#include "pulseways.h"
#include "pulses.h"

uint64_t pulseways_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    uint64_t ways[2][33] = {{0}};
    h = pulses(h, bits, seed, n, level);
    for (unsigned i = 0; i < n; ++i) {
        unsigned bit = bits[i];
        for (unsigned len = i+1; len > 1; --len)
            ways[bit][len] += ways[1-bit][len-1];
        ++ways[bit][1];
    }
    for (unsigned len = 1; len <= n; ++len)
        h = fold(fold(h, ways[0][len]), ways[1][len]);
    return h;
}
