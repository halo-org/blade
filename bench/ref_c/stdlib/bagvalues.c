#include "bagvalues.h"

/* For each total value keep the lightest subset that achieves it. */
uint64_t bagvalues_sample(uint64_t h, unsigned seed, unsigned n, unsigned capacity) {
    check(seed < 64 && n && n <= 24 && capacity && capacity <= 80, "bag limits");
    unsigned costs[361] = {0};
    unsigned total = 0;
    for (unsigned i = 0; i < n; ++i) {
        unsigned weight = 1 + (seed*7 + i*i + 11*i) % 19;
        unsigned value = 1 + (seed + 3*i + seed*i) % 15;
        for (unsigned j = total + 1; j <= total + value; ++j) costs[j] = 81;
        total += value;
        for (unsigned j = total; j >= value; --j) {
            unsigned cost = costs[j-value] + weight;
            if (cost < costs[j]) costs[j] = cost;
        }
    }
    unsigned best[81] = {0};
    for (unsigned j = 1; j <= total; ++j)
        if (costs[j] <= capacity) best[costs[j]] = j;
    unsigned changes = 0;
    for (unsigned j = 1; j <= capacity; ++j) {
        if (best[j] < best[j-1]) best[j] = best[j-1];
        changes += best[j] > best[j-1];
        h = fold(h, best[j]);
    }
    unsigned min_room = capacity;
    while (min_room && best[min_room - 1] == best[capacity]) --min_room;
    return fold(fold(h, min_room), changes);
}
