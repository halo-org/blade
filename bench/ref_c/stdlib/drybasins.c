#include "drybasins.h"

/* Drain from the perimeter, finalizing the lowest accessible cell first. */
uint64_t drybasins_sample(uint64_t h, unsigned seed, unsigned n, unsigned levels) {
    check(seed < 64 && n && n <= 8 && levels && levels <= 16, "basin limits");
    unsigned ground[64], escape[64], done[64] = {0};
    for (unsigned i = 0; i < n*n; ++i) {
        ground[i] = (19*seed + 11*i + ((i+3)*(i+7)*(seed+5))%101)%levels;
        h = fold(h, ground[i]);
        unsigned y = i/n, x = i%n;
        escape[i] = !x || !y || x+1 == n || y+1 == n ? ground[i] : levels;
    }
    for (unsigned step = 0; step < n*n; ++step) {
        unsigned cell = 0, low = levels;
        for (unsigned i = 0; i < n*n; ++i)
            if (!done[i] && escape[i] < low) {
                cell = i;
                low = escape[i];
            }
        check(low < levels, "no reachable cell");
        done[cell] = 1;
        for (unsigned j = 0; j < n*n; ++j) {
            if (done[j]) continue;
            int dx = (int)(j%n) - (int)(cell%n), dy = (int)(j/n) - (int)(cell/n);
            if (abs(dx) + abs(dy) != 1) continue;
            unsigned next = ground[j] > low ? ground[j] : low;
            if (next < escape[j]) escape[j] = next;
        }
    }
    unsigned volume = 0, wet = 0;
    for (unsigned i = 0; i < n*n; ++i) {
        h = fold(h, escape[i]);
        volume += escape[i] - ground[i];
        wet += escape[i] > ground[i];
    }
    return fold(fold(h, volume), wet);
}
