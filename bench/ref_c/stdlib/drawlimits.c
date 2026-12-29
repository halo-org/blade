#include "drawlimits.h"

/* Keep distances unsigned even when the interval spans all signed words.
   A wrapped width of zero represents 2^64 possible draws. */
uint64_t drawlimits_sample(uint64_t h, unsigned seed, unsigned bits, unsigned mode) {
    uint64_t state = (uint64_t)seed * UINT64_C(0xd1342543de82ef95);
    uint64_t width = UINT64_C(1) << bits;
    uint64_t base = UINT64_C(1) << 63;
    if (mode == 1) base = 0 - width/2;
    if (mode == 2) base -= width;
    if (mode == 3) width = seed%2 ? base + width : 0;
    for (unsigned i = 0; i < 24; ++i) {
        uint64_t a = random64(&state), b = random64(&state);
        if (width) {
            a %= width;
            b %= width;
        }
        h = fold(fold(fold(h, base+a), (base+a) >> 48), b);
        uint64_t lower = a < b ? a : b;
        base += lower;
        width = (a < b ? b : a) - lower + 1;
    }
    return fold(h, state);
}
