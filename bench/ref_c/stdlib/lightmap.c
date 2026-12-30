#include "lightmap.h"

/* Cast rays from each lamp. Rays stop at walls, not at other lamps. */
uint64_t lightmap_sample(uint64_t h, unsigned seed, unsigned n, unsigned density) {
    check(seed < 64 && n && n <= 8 && density <= 13, "lighting limits");
    uint64_t walls = 0, lamps = 0;
    for (unsigned i = 0; i < n*n; ++i) {
        unsigned x = (7*i + 23*seed + (3*i*i + 5*seed*i)%101)%16;
        if (x < 3) lamps |= UINT64_C(1) << i;
        else if (x < 3 + density) walls |= UINT64_C(1) << i;
    }
    uint64_t across = lamps, down = lamps;
    int size = (int)n;
    for (int i = 0; i < size*size; ++i) {
        if (!(lamps & (UINT64_C(1) << i))) continue;
        int row = i / size, col = i % size;
        for (int step = -1; step <= 1; step += 2) {
            for (int x = col + step; x >= 0 && x < size; x += step) {
                uint64_t bit = UINT64_C(1) << (row*size + x);
                if (walls & bit) break;
                across |= bit;
            }
            for (int y = row + step; y >= 0 && y < size; y += step) {
                uint64_t bit = UINT64_C(1) << (y*size + col);
                if (walls & bit) break;
                down |= bit;
            }
        }
    }
    unsigned count = 0;
    for (uint64_t lit = across | down; lit; lit &= lit - 1) ++count;
    h = fold(fold(h, walls), lamps);
    return fold(fold(fold(h, across), down), count);
}
