#include "pulseweave.h"
#include "pulses.h"

uint64_t pulseweave_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    for (unsigned length = 1; length <= n; ++length) {
        unsigned best = 0, ties = 0;
        for (unsigned first = 0; first < 2; ++first) {
            unsigned copy[32], cost = 0, i;
            for (i = 0; i < length; ++i) copy[i] = bits[i];
            for (i = 0; i < length; ++i) {
                unsigned need = (i+first)%2, j = i;
                while (j < length && copy[j] != need) ++j;
                if (j == length) break;
                cost += j-i;
                while (j > i) {
                    copy[j] = copy[j-1];
                    --j;
                }
                copy[i] = need;
            }
            if (i < length) continue;
            if (!ties || cost < best) {
                best = cost;
                ties = 0;
            }
            if (cost == best) ++ties;
        }
        h = fold(fold(h, best), ties);
    }
    return h;
}
