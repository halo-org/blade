#include "pulsechains.h"
#include "pulses.h"

uint64_t pulsechains_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    /* Equal adjacent bits split the signal into independent alternating
       chains. With d dominoes a chain of length m has m-d tiles. */
    uint64_t left = 1, used = 0, ways = 1, total = 0;
    unsigned m = 0;
    for (unsigned i = 0; i < n; ++i) {
        if (i && bits[i] == bits[i-1]) {
            left = ways;
            used = total;
            m = 0;
        }
        ++m;
        uint64_t combinations = 1, count = 1, tiles = 0;
        for (unsigned d = 0; 2*d+2 <= m; ++d) {
            /* Advance from C(m-d,d) to C(m-d-1,d+1). */
            combinations = combinations * (m-2*d) * (m-2*d-1) / ((m-d)*(d+1));
            count += combinations;
            tiles += combinations * (d+1);
        }
        ways = left * count;
        total = used * count + left * tiles;
        h = fold(fold(h, ways), total);
    }
    return h;
}
