#include "spinloads.h"

/* Slide one site at a time. A window can wrap more than once. */
uint64_t spinloads_sample(uint64_t h, unsigned seed, unsigned n, unsigned width) {
    check(seed < 64 && n && n <= 64 && width && width <= 17, "load limits");
    unsigned loads[64], sum = 0, peak = 0, first = 0, ties = 0;
    for (unsigned i = 0; i < n; ++i) {
        loads[i] = (13*i + 19*seed + (7*i*i + 5*i*seed)%103)%64;
        h = fold(h, loads[i]);
    }
    for (unsigned i = 0; i < width; ++i) sum += loads[i%n];
    for (unsigned i = 0; i < n; ++i) {
        if (sum > peak) {
            peak = sum;
            first = i;
            ties = 0;
        }
        if (sum == peak) ++ties;
        h = fold(h, sum);
        sum = sum - loads[i] + loads[(i + width)%n];
    }
    return fold(fold(h, first), ties);
}
