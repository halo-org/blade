#include "pulsereserve.h"
#include "pulses.h"

uint64_t pulsereserve_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    for (unsigned start = 0; start < n; ++start) {
        /* Cover each shortfall only when it first occurs. */
        unsigned supply = 0, reserve = 0, last = 0;
        for (unsigned t = 0; t < n; ++t) {
            if (bits[(start+t)%n]) supply += 2;
            else if (supply) --supply;
            else {
                ++reserve;
                last = t+1;
            }
        }
        h = fold(fold(h, reserve), last);
    }
    return h;
}
