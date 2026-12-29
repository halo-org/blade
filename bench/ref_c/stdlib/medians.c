#include "medians.h"

/* Keep a sliding histogram. The first cumulative count to reach half the
   width picks the lower of two central scores for even windows. */
uint64_t medians_sample(uint64_t h, unsigned seed, unsigned width, unsigned kinds) {
    check(width && width <= 33 && kinds && kinds <= 127, "median limits");
    unsigned freq[127] = {0}, scores[56];
    for (unsigned i = 0; i < width + 23; ++i) {
        scores[i] = (11*seed + 7*i + (i*seed + i*i)%53) % kinds;
        ++freq[scores[i]];
        if (i + 1 < width) continue;
        if (i >= width) --freq[scores[i-width]];
        unsigned median = 0, below = 0;
        while (2*(below + freq[median]) < width) below += freq[median++];
        unsigned deviation = 0;
        for (unsigned j = 0; j < kinds; ++j) {
            unsigned distance = j < median ? median - j : j - median;
            deviation += distance * freq[j];
        }
        h = fold(fold(fold(h, median), freq[median]), deviation);
    }
    return h;
}
