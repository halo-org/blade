#include "orbitlens.h"

uint64_t orbitlens_sample(uint64_t h, unsigned seed, unsigned n, unsigned stride) {
    check(seed < 64 && n && n <= 32 && stride && stride <= 31, "orbit limits");
    unsigned next[32], cycles = 0;
    for (unsigned i = 0; i < n; ++i) {
        unsigned x = 11*seed + 7*i + (5*i*i + 3*seed*i + 7)%89;
        next[i] = (i + x%stride)%n;
        h = fold(h, next[i]);
    }

    /* The meeting point lies a whole number of laps from the start.
       Reset one walker, then advance both at unit speed to the entry. */
    for (unsigned i = 0; i < n; ++i) {
        unsigned slow = next[i], fast = next[next[i]];
        while (slow != fast) {
            slow = next[slow];
            fast = next[next[fast]];
        }
        unsigned tail = 0, entry = i;
        while (entry != slow) {
            slow = next[slow];
            entry = next[entry];
            ++tail;
        }
        unsigned period = 1;
        for (unsigned j = next[entry]; j != entry; j = next[j]) ++period;
        cycles += tail == 0;
        h = fold(fold(fold(h, tail), period), entry);
    }
    return fold(h, cycles);
}
