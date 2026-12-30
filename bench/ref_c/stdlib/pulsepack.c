#include "pulsepack.h"
#include "pulses.h"

uint64_t pulsepack_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    /* For each prefix either omit the last bit or take it and skip
       its neighbor. The two sets of optimal choices are disjoint. */
    unsigned best[34] = {0}, ways[34] = {1,1};
    for (unsigned i = 0; i < n; ++i) {
        best[i+2] = best[i+1];
        ways[i+2] = ways[i+1];
        if (bits[i]) {
            if (best[i]+1 > best[i+1]) {
                best[i+2] = best[i]+1;
                ways[i+2] = ways[i];
            } else if (best[i]+1 == best[i+1]) ways[i+2] += ways[i];
        }
        h = fold(fold(h, best[i+2]), ways[i+2]);
    }
    return h;
}
