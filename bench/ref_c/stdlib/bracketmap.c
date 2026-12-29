#include "bracketmap.h"

/* Search backwards from each close. Skip an opener for each intervening
   close before pairing the current close with the next opener. */
uint64_t bracketmap_sample(uint64_t h, unsigned seed, unsigned n, unsigned density) {
    check(seed < 64 && n && n <= 64 && density <= 16, "bracket limits");
    uint64_t opens = 0, paired = 0;
    unsigned unmatched = n;
    for (unsigned i = 0; i < n; ++i) {
        unsigned distance = 0;
        if ((11*i + 3*seed + (7*i*i + i*seed)%47)%16 < density) {
            opens |= UINT64_C(1) << i;
        } else {
            unsigned skip = 0;
            for (unsigned j = i; j > 0;) {
                --j;
                if (!(opens & (UINT64_C(1) << j))) ++skip;
                else if (skip) --skip;
                else {
                    distance = i - j;
                    paired |= (UINT64_C(1) << i) | (UINT64_C(1) << j);
                    unmatched -= 2;
                    break;
                }
            }
        }
        h = fold(h, distance);
    }
    return fold(fold(fold(h, opens), paired), unmatched);
}
