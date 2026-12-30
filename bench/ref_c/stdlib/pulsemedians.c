#include "pulsemedians.h"
#include "pulses.h"

uint64_t pulsemedians_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32], cost[32] = {0};
    h = pulses(h, bits, seed, n, level);
    for (unsigned i = 0; i < n; ++i) {
        /* Charge each possible depot for serving the new site, including
           depots that will not become available until a later prefix. */
        if (bits[i]) {
            for (unsigned j = 0; j < n; ++j)
                cost[j] += i < j ? j-i : i-j;
        }
        unsigned best = cost[0], ways = 1;
        for (unsigned j = 1; j <= i; ++j) {
            if (cost[j] < best) {
                best = cost[j];
                ways = 0;
            }
            if (cost[j] == best) ++ways;
        }
        h = fold(fold(h, best), ways);
    }
    return h;
}
