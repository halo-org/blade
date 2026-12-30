#include "queenview.h"

/* Stop each ray at the first blocker, even if another queen is behind it. */
uint64_t queenview_sample(uint64_t h, unsigned seed, unsigned n, unsigned density) {
    check(seed < 64 && n && n <= 8 && density <= 16, "queen limits");
    uint64_t board = 0;
    for (unsigned i = 0; i < n*n; ++i)
        if ((13*seed + 17*i + (7*i*i + 3*seed*i + 11)%83)%16 < density)
            board |= UINT64_C(1) << i;
    h = fold(h, board);
    int side = (int)n;
    for (int i = 0; i < side*side; ++i) {
        if (!((board >> i) & 1)) continue;
        unsigned visible = 0;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (!dx && !dy) continue;
                int x = i%side + dx, y = i/side + dy;
                while (x >= 0 && x < side && y >= 0 && y < side) {
                    if ((board >> (y*side+x)) & 1) {
                        ++visible;
                        break;
                    }
                    x += dx;
                    y += dy;
                }
            }
        }
        h = fold(h, visible);
    }
    return h;
}
