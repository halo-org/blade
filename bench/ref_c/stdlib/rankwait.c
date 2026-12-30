#include "rankwait.h"
#include "deal.h"

uint64_t rankwait_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32], left[32], finish[32], tick = 0, pending = n;
    h = deal(h, cards, seed, n, reach);
    for (unsigned i = 0; i < n; ++i)
        left[i] = cards[i] + 1;
    while (pending) {
        for (unsigned i = 0; i < n; ++i) {
            if (!left[i]) continue;
            ++tick;
            if (!--left[i]) {
                finish[i] = tick;
                --pending;
            }
        }
    }
    unsigned score = 0;
    for (unsigned i = 0; i < n; ++i) {
        h = fold(h, finish[i]);
        score += finish[i]*(i+1);
    }
    return fold(h, score);
}
