#include "pulsebursts.h"
#include "pulses.h"

uint64_t pulsebursts_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    uint64_t ways[33] = {1}, pieces[33] = {0};
    for (unsigned end = 1; end <= n; ++end) {
        /* Every segment must contain an odd number of lit sites. Try each
           last segment, adding one piece to every compatible partition. */
        unsigned lit = 0;
        for (unsigned j = end; j; --j) {
            lit += bits[j-1];
            if (lit % 2) {
                ways[end] += ways[j-1];
                pieces[end] += ways[j-1] + pieces[j-1];
            }
        }
        h = fold(fold(h, ways[end]), pieces[end]);
    }
    return h;
}
