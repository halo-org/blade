#include "pulseholds.h"
#include "pulses.h"

uint64_t pulseholds_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32], load[32], active = 0;
    h = pulses(h, bits, seed, n, level);
    for (unsigned i = 0; i < n; ++i) {
        active += bits[i];
        if (i >= 5) active -= bits[i-5];
        load[i] = active;
    }
    for (unsigned width = 1; width <= n; ++width) {
        /* Keep candidate minima in increasing order of load. */
        unsigned queue[32], head = 0, end = 0, best = 0, ties = 0;
        for (unsigned i = 0; i < n; ++i) {
            if (head < end && queue[head]+width <= i) ++head;
            while (head < end && load[queue[end-1]] >= load[i]) --end;
            queue[end++] = i;
            if (i+1 < width) continue;
            unsigned low = load[queue[head]];
            if (low > best) {
                best = low;
                ties = 0;
            }
            if (low == best) ++ties;
        }
        h = fold(fold(h, best), ties);
    }
    return h;
}
