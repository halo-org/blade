#include "pulsegaps.h"
#include "pulses.h"

uint64_t pulsegaps_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32], queue[32], dist[32], tail = 0;
    h = pulses(h, bits, seed, n, level);
    for (unsigned i = 0; i < n; ++i) {
        dist[i] = bits[i] ? 0 : n;
        if (bits[i]) queue[tail++] = i;
    }
    for (unsigned head = 0; head < tail; ++head) {
        unsigned at = queue[head];
        unsigned neighbors[2] = {(at+n-1)%n, (at+1)%n};
        for (unsigned j = 0; j < 2; ++j) {
            unsigned next = neighbors[j];
            if (dist[next] != n) continue;
            dist[next] = dist[at] + 1;
            queue[tail++] = next;
        }
    }
    unsigned largest = 0;
    uint64_t mask = 0;
    for (unsigned i = 0; i < n; ++i) {
        h = fold(h, dist[i]);
        if (dist[i] > largest) {
            largest = dist[i];
            mask = 0;
        }
        if (dist[i] == largest) mask |= UINT64_C(1) << i;
    }
    return fold(fold(h, largest), mask);
}
