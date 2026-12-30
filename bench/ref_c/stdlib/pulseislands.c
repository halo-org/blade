#include "pulseislands.h"
#include "pulses.h"

uint64_t pulseislands_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    for (unsigned skip = 0; skip < n; ++skip) {
        unsigned run = 0, longest = 0, islands = 0;
        for (unsigned i = 0; i < n; ++i) {
            if (i == skip) continue;
            if (bits[i]) {
                if (!run) ++islands;
                if (++run > longest) longest = run;
            } else run = 0;
        }
        h = fold(fold(h, longest), islands);
    }
    return h;
}
