#include "pulseranks.h"
#include "pulses.h"

uint64_t pulseranks_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    unsigned rank[32] = {0}, ties[32] = {0};
    for (unsigned shift = 0; shift < n; ++shift) {
        /* Scan backwards to keep the first mismatch at or after i.
           The initial lap accounts for comparisons across the seam. */
        int order = 0;
        for (unsigned step = 2*n; step; --step) {
            unsigned i = (step-1)%n, j = (i+shift)%n;
            if (bits[i] != bits[j]) order = bits[i] ? 1 : -1;
            if (step <= n) {
                rank[i] += order > 0;
                ties[i] += order == 0;
            }
        }
    }
    for (unsigned i = 0; i < n; ++i) h = fold(fold(h, rank[i]), ties[i]);
    return h;
}
