#include "pulseunique.h"
#include "pulses.h"

uint64_t pulseunique_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    uint64_t ways[33] = {1}, lengths[33] = {0};
    uint64_t count = 0, total = 0;
    for (unsigned i = 0; i < n; ++i) {
        /* Give each word its leftmost embedding. Only the first occurrence
           of either next bit can extend an embedding ending at i. */
        unsigned seen = 0;
        for (unsigned j = i; j < n && seen != 3; ++j) {
            unsigned flag = 1u << bits[j];
            if (seen & flag) continue;
            seen |= flag;
            ways[j+1] += ways[i];
            lengths[j+1] += lengths[i] + ways[i];
        }
        count += ways[i+1];
        total += lengths[i+1];
        h = fold(fold(h, count), total);
    }
    return h;
}
