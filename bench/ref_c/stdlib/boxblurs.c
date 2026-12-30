#include "boxblurs.h"

/* Combine horizontal sums vertically. Delay division until both
   dimensions have been clipped to avoid rounding individual rows. */
uint64_t boxblurs_sample(uint64_t h, unsigned seed, unsigned n, unsigned radius) {
    check(seed < 64 && n && n <= 8 && radius <= 7, "box filter limits");
    unsigned sums[8][8] = {{0}}, widths[8] = {0};
    for (unsigned x = 0; x < n; ++x) {
        for (unsigned c = 0; c < n; ++c) {
            if (c + radius < x || x + radius < c) continue;
            ++widths[x];
            for (unsigned r = 0; r < n; ++r) {
                unsigned i = r*n + c;
                sums[r][x] += (11*i + 19*seed + 3*i*seed + i*i)%256;
            }
        }
    }
    uint64_t bright = 0;
    unsigned count = 0;
    for (unsigned y = 0; y < n; ++y) {
        for (unsigned x = 0; x < n; ++x) {
            unsigned total = 0;
            for (unsigned r = 0; r < n; ++r)
                if (r + radius >= y && y + radius >= r) total += sums[r][x];
            unsigned pixel = total/(widths[x]*widths[y]);
            h = fold(h, pixel);
            if (pixel >= 128) {
                bright |= UINT64_C(1) << (y*n + x);
                ++count;
            }
        }
    }
    return fold(fold(h, bright), count);
}
