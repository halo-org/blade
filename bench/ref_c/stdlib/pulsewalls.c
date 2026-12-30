#include "pulsewalls.h"
#include "pulses.h"

uint64_t pulsewalls_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    unsigned heights[32], rise = 0, best = 0, ties = 0;
    for (unsigned i = 0; i < n; ++i) {
        rise = bits[i] ? rise+1 : 0;
        heights[i] = rise;
        unsigned low = rise;
        for (unsigned width = 1; width <= i+1; ++width) {
            unsigned bar = heights[i+1-width];
            if (bar < low) low = bar;
            unsigned area = low*width;
            if (area > best) {
                best = area;
                ties = 0;
            }
            if (area == best) ++ties;
        }
        h = fold(fold(h, best), ties);
    }
    return h;
}
