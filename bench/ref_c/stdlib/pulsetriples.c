#include "pulsetriples.h"
#include "pulses.h"

uint64_t pulsetriples_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    uint64_t masks[32] = {0};
    unsigned counts[32] = {0};
    for (unsigned a = 0; a < n; ++a) {
        for (unsigned b = a+2; b < n; b += 2) {
            unsigned mid = (a+b)/2;
            if (bits[a] == bits[b] && bits[a] != bits[mid]) {
                masks[mid] |= UINT64_C(1) << (mid-a-1);
                ++counts[mid];
            }
        }
    }
    for (unsigned i = 0; i < n; ++i) h = fold(fold(h, masks[i]), counts[i]);
    return h;
}
