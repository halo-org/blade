#include "pulsereverse.h"
#include "pulses.h"

uint64_t pulsereverse_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    /* Identify each outcome by the sites changed by one nonempty reversal.
       Appending a bit preserves every old mask. At most 528 intervals can
       occupy the table, and width zero denotes an unused entry. */
    uint64_t masks[1021], word = 0;
    unsigned widths[1021] = {0}, count = 0, total = 0;
    for (unsigned end = 0; end < n; ++end) {
        word |= (uint64_t)bits[end] << end;
        uint64_t reversed = 0;
        for (unsigned width = 1; width <= end+1; ++width) {
            unsigned start = end+1-width;
            reversed = (reversed >> 1) | ((uint64_t)bits[start] << end);
            uint64_t mask = reversed ^ (word & (UINT64_MAX << start));
            unsigned p = mask % 1021;
            while (widths[p] && masks[p] != mask) p = (p+1)%1021;
            if (!widths[p]) {
                masks[p] = mask;
                ++count;
            } else if (widths[p] <= width) continue;
            total = total - widths[p] + width;
            widths[p] = width;
        }
        h = fold(fold(h, count), total);
    }
    return h;
}
