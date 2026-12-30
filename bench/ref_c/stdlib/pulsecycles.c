#include "pulsecycles.h"
#include "pulses.h"

uint64_t pulsecycles_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    /* Insertion-sort labels stably. The minimum swaps and largest
       cycle can be measured on the inverse permutation as well. */
    unsigned order[32];
    for (unsigned i = 0; i < n; ++i) {
        unsigned pos = i;
        while (pos && bits[order[pos-1]] > bits[i]) {
            order[pos] = order[pos-1];
            --pos;
        }
        order[pos] = i;
        unsigned copy[32], moves = 0, largest = 1;
        for (unsigned j = 0; j <= i; ++j) copy[j] = order[j];
        for (unsigned j = 0; j <= i; ++j) {
            unsigned size = 1;
            while (copy[j] != j) {
                unsigned k = copy[j];
                copy[j] = copy[k];
                copy[k] = k;
                ++moves;
                ++size;
            }
            if (size > largest) largest = size;
        }
        h = fold(fold(h, moves), largest);
    }
    return h;
}
