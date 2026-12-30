#include "rankleaps.h"
#include "deal.h"

/* Breadth-first search from one starting slot. */
static unsigned jumps(const unsigned *cards, unsigned n, unsigned start) {
    unsigned queue[32], seen[32] = {0}, distance[32] = {0}, count = 1;
    queue[0] = start;
    seen[start] = 1;
    for (unsigned head = 0; head < count; ++head) {
        unsigned i = queue[head], step = cards[i];
        if (!step) return distance[i];
        unsigned next[] = {step <= i ? i - step : n, i + step};
        for (unsigned dir = 0; dir < 2; ++dir) {
            unsigned j = next[dir];
            if (j < n && !seen[j]) {
                seen[j] = 1;
                distance[j] = distance[i] + 1;
                queue[count++] = j;
            }
        }
    }
    return n;
}

uint64_t rankleaps_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32], reachable = 0;
    h = deal(h, cards, seed, n, reach);
    for (unsigned i = 0; i < n; ++i) {
        unsigned distance = jumps(cards, n, i);
        h = fold(h, distance);
        reachable += distance < n;
    }
    return fold(h, reachable);
}
