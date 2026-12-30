#include "pulsepairs.h"
#include "pulses.h"

uint64_t pulsepairs_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32], positions[32], pairs[32] = {0}, size = 0;
    h = pulses(h, bits, seed, n, level);
    for (unsigned i = 0; i < n; ++i)
        if (bits[i]) positions[size++] = i;
    for (unsigned i = 0; i < size; ++i)
        for (unsigned j = 0; j < size; ++j)
            ++pairs[(n + positions[j] - positions[i])%n];

    unsigned energy = 0;
    for (unsigned i = 0; i < n; ++i) {
        h = fold(h, pairs[i]);
        energy += pairs[i]*pairs[i];
    }
    return fold(h, energy);
}
