#include "pulsepaths.h"
#include "pulses.h"

uint64_t pulsepaths_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    unsigned cost[33] = {0}, ways[33] = {1};
    for (unsigned end = 1; end <= n; ++end) {
        unsigned best = 65;
        for (unsigned jump = 1; jump <= 3 && jump <= end; ++jump) {
            unsigned start = end - jump;
            if (cost[start] < best) {
                best = cost[start];
                ways[end] = 0;
            }
            if (cost[start] == best) ways[end] += ways[start];
        }
        cost[end] = best + 1 + bits[end-1];
        h = fold(fold(h, cost[end]), ways[end]);
    }
    return h;
}
