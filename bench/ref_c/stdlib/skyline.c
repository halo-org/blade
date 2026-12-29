#include "skyline.h"

/* Pop each bar at its first strictly lower right neighbor. Keep the
   earliest left endpoint of each distinct active height. */
uint64_t skyline_sample(uint64_t h, unsigned seed, unsigned n, unsigned levels) {
    check(seed < 64 && n && n <= 61 && levels && levels <= 63, "skyline limits");
    unsigned height[61], start[61], depth = 0, best = 0;
    uint64_t winners = 0;
    for (unsigned i = 0; i <= n; ++i) {
        unsigned bar = i == n ? 0 : 1 + (seed*5 + i*7 + (seed*i + i*i)%17) % levels;
if (bar) h = fold(h, bar);
        unsigned x = i;
        while (depth && height[depth-1] > bar) {
            --depth;
            x = start[depth];
            unsigned area = (i - x) * height[depth];
            if (area > best) {
                best = area;
                winners = 0;
            }
            if (area == best) winners |= UINT64_C(1) << x;
        }
        if (bar && (!depth || height[depth-1] < bar)) {
            height[depth] = bar;
            start[depth++] = x;
        }
    }
    return fold(fold(h, best), winners);
}
