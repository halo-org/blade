#include "pulsetowers.h"
#include "pulses.h"

uint64_t pulsetowers_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32], heights[32];
    h = pulses(h, bits, seed, n, level);
    for (unsigned i = 0; i < n; ++i) {
        unsigned height = 0;
        for (unsigned j = 0; j < 5 && j <= i; ++j) height += bits[i-j] << j;
        heights[i] = height;
        /* Only a strictly higher interior tower can block an endpoint. */
        unsigned between = 0, visible = 0, equal = 0;
        for (unsigned j = i; j && between <= height; --j) {
            unsigned other = heights[j-1];
            if (other >= between) {
                ++visible;
                if (other == height) ++equal;
                between = other;
            }
        }
        h = fold(fold(h, visible), equal);
    }
    return h;
}
