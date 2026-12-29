#include "deadlines.h"

/* Time is the number of ticks left before the clock stops. Group tags
   by this small integer and retain arrival order within each group. */
uint64_t deadlines_sample(uint64_t h, unsigned seed, uint64_t left, uint64_t period) {
    unsigned remaining[32];
    for (unsigned i = 0; i < 32; ++i) {
        unsigned delay = (unsigned)((17*seed + 5*i) % period);
        remaining[i] = delay < left ? (unsigned)left-delay : 0;
    }
    unsigned count = 32, next = (unsigned)left+1;
    const unsigned stops[] = {(unsigned)(left-left/2), 1, 0};
    for (unsigned round = 0; round < 3; ++round) {
        h = fold(h, UINT64_MAX-stops[round]);
        while (next > stops[round]) {
            --next;
            for (unsigned i = 0; i < 32; ++i) {
                if (remaining[i] == next) {
                    h = fold(fold(h, UINT64_MAX-next), i+1);
                    --count;
                }
            }
        }
        h = fold(h, count);
    }
    return h;
}
