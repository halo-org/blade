#include "pulseruns.h"
#include "pulses.h"

uint64_t pulseruns_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32], cost[2][33] = {{0}};
    uint64_t ways[2][33] = {{1}, {1}};
    h = pulses(h, bits, seed, n, level);
    for (unsigned runs = 1; runs <= n; ++runs) {
        /* Try every start of the last run. Shorter prefixes still hold
           solutions with one fewer run, ending in the opposite bit. */
        for (unsigned end = n; end >= runs; --end) {
            for (unsigned bit = 0; bit < 2; ++bit) {
                unsigned edits = 0, best = n+1;
                uint64_t count = 0;
                for (unsigned start = end; start >= runs; --start) {
                    unsigned prefix = start-1;
                    edits += bits[prefix] != bit;
                    uint64_t choices = ways[1-bit][prefix];
                    if (!choices) continue;
                    unsigned candidate = edits + cost[1-bit][prefix];
                    if (candidate < best) {
                        best = candidate;
                        count = 0;
                    }
                    if (candidate == best) count += choices;
                }
                cost[bit][end] = best;
                ways[bit][end] = count;
            }
        }
        unsigned a = cost[0][n], b = cost[1][n];
        h = fold(h, a < b ? a : b);
        h = fold(h, (a <= b ? ways[0][n] : 0) + (b <= a ? ways[1][n] : 0));
    }
    return h;
}
