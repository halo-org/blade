#include "pulsevote.h"
#include "pulses.h"

uint64_t pulsevote_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned state[32], next[32], changed = 0;
    h = pulses(h, state, seed, n, level);
    for (unsigned tick = 1; tick <= n; ++tick) {
        uint64_t mask = 0;
        for (unsigned i = 0; i < n; ++i) {
            unsigned votes = state[(i+n-1)%n] + state[i] + state[(i+1)%n];
            next[i] = votes >= 2;
            if (state[i] != next[i]) changed = tick;
            mask |= (uint64_t)next[i] << i;
        }
        h = fold(h, mask);
        for (unsigned i = 0; i < n; ++i) state[i] = next[i];
    }
    return fold(h, changed);
}
