#include "deltapack.h"

uint64_t deltapack_sample(uint64_t h, unsigned seed, unsigned n, unsigned span) {
    check(seed < 64 && n && n <= 32 && span <= 1048576, "delta limits");
    int samples[32], previous = 0;
    uint8_t wire[128];
    unsigned used = 0;
    for (unsigned i = 0; i < n; ++i) {
        unsigned tick = i - i/4;
        samples[i] = (int)(((seed + tick)%2)*span + (17*seed + 13*tick)%31);
        int delta = samples[i] - previous;
        unsigned code = (unsigned)(delta < 0 ? -2*delta - 1 : 2*delta);
        do {
            unsigned digit = code % 128;
            code /= 128;
            wire[used++] = (uint8_t)(code ? digit + 128 : digit);
        } while (code);
        previous = samples[i];
    }
    h = fold(h, used);
    for (unsigned i = 0; i < used; ++i) h = fold(h, wire[i]);
    unsigned code = 0, factor = 1, count = 0;
    int value = 0;
    for (unsigned i = 0; i < used; ++i) {
        code += factor * (wire[i] % 128);
        if (wire[i] >= 128) {
            factor *= 128;
            continue;
        }
        int magnitude = (int)(code/2);
        value += code%2 ? -magnitude - 1 : magnitude;
        check(count < n && value == samples[count], "delta round trip");
        h = fold(h, (unsigned)value);
        ++count;
        code = 0;
        factor = 1;
    }
    check(count == n && factor == 1, "delta end");
    return h;
}
