#include "rangefills.h"

/* Index directly by key. A zero value denotes a hole in the range. */
uint64_t rangefills_sample(uint64_t h, unsigned i, unsigned removed, unsigned limit) {
    unsigned values[512] = {0};
    for (unsigned key = 0; key < 512; key += 4) values[key] = key+17;
    for (unsigned j = 0; j < removed; ++j) {
        unsigned key = 4*((i + j*53)%128);
        values[key] = 0;
        if (j%2 == 0) values[key+1] = 1024+j;
    }
    unsigned count = 0;
    for (unsigned k = i; k <= i+319 && count < limit; ++k) {
        if (!values[k]) continue;
        h = fold(fold(h, k), values[k]);
        ++count;
    }
    return fold(h, count);
}
