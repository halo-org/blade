#include "turns.h"

/* Model the logical sequence after rotation as a suffix of a repeating
   range, then append only as many new values as the removals permit. */
uint64_t turns_sample(uint64_t h, unsigned seed, uint64_t take, uint64_t burst) {
    uint64_t start = seed * 127;
    uint64_t values[64];
    for (unsigned i = 0; i < 64; ++i) values[i] = start + (seed+i) % 64;
    for (unsigned i = 0; i < take; ++i) h = fold(h, values[i]);
    size_t count = 64-take;
    memmove(values, values+take, count*sizeof(*values));
    for (unsigned i = 0; i < burst; ++i) {
        h = fold(h, i < take);
        if (i < take) values[count++] = start+64+i;
    }
    h = fold(h, count);
    for (size_t i = count; i; --i) h = fold(h, values[i-1]);
    for (size_t i = 0; i < count; ++i) h = fold(h, values[i]);
    return fold(h, 1);
}
