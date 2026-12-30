#define _POSIX_C_SOURCE 200809L
#include "candyrows.h"
#include "../timer.h"

static uint64_t candyrows(unsigned n, unsigned levels) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = candyrows_sample(h, i, n, levels);
    return h;
}

void bench_candyrows(void) {
    uint64_t start;
    start = now_ns();
    measure("candyrows-11-levels-2", 64, start, candyrows(11, 2), 0x9da376663938924b);
    start = now_ns();
    measure("candyrows-11-levels-3", 64, start, candyrows(11, 3), 0x04de852d84a7cd8c);
    start = now_ns();
    measure("candyrows-11-levels-7", 64, start, candyrows(11, 7), 0xb690adf4f63136b1);
    start = now_ns();
    measure("candyrows-11-levels-19", 64, start, candyrows(11, 19), 0xfd2246e3435768af);
    start = now_ns();
    measure("candyrows-23-levels-2", 64, start, candyrows(23, 2), 0x619e1e21ec8dd2b7);
    start = now_ns();
    measure("candyrows-23-levels-3", 64, start, candyrows(23, 3), 0xc2fd8a9d2b3deef2);
    start = now_ns();
    measure("candyrows-23-levels-7", 64, start, candyrows(23, 7), 0xedfd9e3195ce8322);
    start = now_ns();
    measure("candyrows-23-levels-19", 64, start, candyrows(23, 19), 0xa2048dfb24e99c9a);
    start = now_ns();
    measure("candyrows-41-levels-2", 64, start, candyrows(41, 2), 0x995a1cb7a4f64b0b);
    start = now_ns();
    measure("candyrows-41-levels-3", 64, start, candyrows(41, 3), 0x9034de4ce669ac47);
    start = now_ns();
    measure("candyrows-41-levels-7", 64, start, candyrows(41, 7), 0x94e03ff365aa867f);
    start = now_ns();
    measure("candyrows-41-levels-19", 64, start, candyrows(41, 19), 0xe6b23a10fa6f996d);
    start = now_ns();
    measure("candyrows-64-levels-2", 64, start, candyrows(64, 2), 0x9056ccd6e9059953);
    start = now_ns();
    measure("candyrows-64-levels-3", 64, start, candyrows(64, 3), 0xb478f2373b52edec);
    start = now_ns();
    measure("candyrows-64-levels-7", 64, start, candyrows(64, 7), 0xc8d83758a81ebe79);
    start = now_ns();
    measure("candyrows-64-levels-19", 64, start, candyrows(64, 19), 0x040fbea09c3f2338);
}
