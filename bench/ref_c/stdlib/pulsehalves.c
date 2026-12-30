#include "pulsehalves.h"
#include "pulses.h"

uint64_t pulsehalves_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    uint64_t prefix = 0;
    for (unsigned i = 0; i < n; ++i) {
        prefix = 2*prefix + bits[i];
        uint64_t value = prefix;
        unsigned steps = 0, adds = 0;
        while (value > 1) {
            if (value & 1) {
                ++value;
                ++adds;
            } else {
                value /= 2;
            }
            ++steps;
        }
        h = fold(fold(h, steps), adds);
    }
    return h;
}
