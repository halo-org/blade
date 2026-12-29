#include "overlays.h"

/* Each capacity admits a known subset of the four keys. A replacement
   changes the value even when no new key would fit. */
static uint64_t hit(uint64_t h, unsigned family, uint64_t bits, uint64_t hi,
                    uint64_t lo, unsigned value) {
    return fold(fold(fold(fold(fold(h, family), bits), hi), lo), value);
}

uint64_t overlays_sample(uint64_t h, unsigned seed, uint64_t bits, uint64_t cap) {
    uint64_t hi = UINT64_C(0x20010db800000000) + seed;
    uint64_t lo = UINT64_C(0x87abcdef01020304) + 17*seed;

    uint64_t high = bits == 63 ? hi & ~UINT64_C(1) : hi;
    uint64_t low = bits <= 64 ? 0 : lo & (UINT64_MAX << (128-bits));
    h = fold(fold(h, 1), 1);
    for (unsigned i = 2; i <= 4; ++i) h = fold(h, cap >= i);
    h = fold(fold(h, 1), cap);
    if (cap >= 2) h = hit(h, 6, 128, hi, lo, 12);
    else h = hit(h, 6, bits, high, low, 15);
    h = hit(h, 6, bits, high, low, 15);
    if (cap >= 3) h = hit(h, 6, bits, high ^ (UINT64_C(1) << 63), low, 13);
    else h = hit(h, 0, 0, 0, 0, 0);
    for (unsigned i = 0; i < 2; ++i) {
        if (cap == 4) h = hit(h, 6, 0, 0, 0, 14);
        else h = hit(h, 0, 0, 0, 0, 0);
    }
    return h;
}
