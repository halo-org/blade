#include "livekeys.h"

uint64_t livekeys_sample(uint64_t h, unsigned seed, unsigned width, unsigned kinds) {
    unsigned counts[64] = {0}, history[96];
    unsigned peak = 0, live = 0;
    check(width && width <= 31 && kinds && kinds <= 64, "frequency limits");
    for (unsigned j = 0; j < 96; ++j) {
        if (j >= width && --counts[history[j-width]] == 0) --live;
        unsigned key = j%9 ? (13*seed + 7*j + j/3 + j*seed%5)%kinds : 0;
        history[j] = key;
        if (!counts[key]++) ++live;
        if (live > peak) peak = live;
        h = fold(fold(fold(h, key), counts[key]), live);
    }
    return fold(h, peak);
}
