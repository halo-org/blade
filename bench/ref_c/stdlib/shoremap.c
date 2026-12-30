#include "shoremap.h"

/* Start in a one-cell border of open sea. Count each side of an island
   as the search encounters it, without ever entering a lake. */
uint64_t shoremap_sample(uint64_t h, unsigned seed, unsigned n, unsigned density) {
    check(seed < 64 && n && n <= 8 && density <= 16, "shore limits");
    enum { WATER, LAND, SEA } grid[100] = {WATER};
    unsigned pitch = n + 2, queue[100] = {0}, tail = 1, coast = 0, lakes = 0;
    uint64_t land = 0, sea = 0;
    for (unsigned i = 0; i < n*n; ++i) {
        unsigned x = 17*i + 7*seed + (3*i*i + 11*seed*i + 3)%89;
        if (x%16 < density) {
            land |= UINT64_C(1) << i;
            grid[(i/n + 1)*pitch + i%n + 1] = LAND;
        }
    }
    grid[0] = SEA;
    for (unsigned head = 0; head < tail; ++head) {
        unsigned pos = queue[head];
        unsigned adjacent[4] = {pos - pitch, pos + pitch, pos - 1, pos + 1};
        for (unsigned j = 0; j < 4; ++j) {
            unsigned next = adjacent[j];
            if (next >= pitch*pitch || (j >= 2 && next/pitch != pos/pitch)) continue;
            if (grid[next] == LAND) ++coast;
            if (grid[next] == WATER) {
                grid[next] = SEA;
                queue[tail++] = next;
            }
        }
    }
    for (unsigned i = 0; i < n*n; ++i) {
        unsigned pos = (i/n + 1)*pitch + i%n + 1;
        if (grid[pos] == SEA) sea |= UINT64_C(1) << i;
        if (grid[pos] == WATER) ++lakes;
    }
    return fold(fold(fold(fold(h, land), sea), lakes), coast);
}
