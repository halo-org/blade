#include "pulsecover.h"
#include "pulses.h"

uint64_t pulsecover_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    unsigned width[33] = {0}, ways[33] = {0}, count = 0;
    for (unsigned i = 0; i < n; ++i) {
        count = 0;
        for (unsigned j = 0; j < n; ++j) {
            if (!bits[(i+j)%n]) continue;
            ++count;
            if (!width[count] || j+1 < width[count]) {
                width[count] = j+1;
                ways[count] = 0;
            }
            if (width[count] == j+1) ++ways[count];
        }
    }
    h = fold(h, count);
    for (unsigned k = 1; k <= count; ++k) h = fold(fold(h, width[k]), ways[k]);
    return h;
}
