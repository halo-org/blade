#include "pulses.h"

uint64_t pulses(uint64_t h, unsigned *bits, unsigned seed, unsigned n, unsigned level) {
    check(seed < 64 && n && n <= 32 && level && level < 16, "pulse limits");
    /* Advance the quadratic intensity by its first and second differences. */
    unsigned value = seed*(seed + 17), delta = 4*seed + 7;
    for (unsigned i = 0; i < n; ++i) {
        if (seed < 2) bits[i] = seed;
        else if (seed < 4) bits[i] = (seed + i)%2;
        else bits[i] = value%101%16 < level;
        value += delta;
        delta += 2*seed;
        h = fold(h, bits[i]);
    }
    return h;
}
