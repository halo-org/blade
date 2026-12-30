#define _POSIX_C_SOURCE 200809L
#include "skipstop.h"
#include "../timer.h"

static uint64_t skipstop(unsigned n, unsigned side) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = skipstop_sample(h, i, n, side);
    return h;
}

void bench_skipstop(void) {
    uint64_t start;
    start = now_ns();
    measure("skipstop-7-side-2", 64, start, skipstop(7, 2), 0x64e0e3fce422795a);
    start = now_ns();
    measure("skipstop-7-side-3", 64, start, skipstop(7, 3), 0xabab360decd421d1);
    start = now_ns();
    measure("skipstop-7-side-5", 64, start, skipstop(7, 5), 0x3778dc7b1a7d1e5f);
    start = now_ns();
    measure("skipstop-7-side-11", 64, start, skipstop(7, 11), 0xae436ba567765f36);
    start = now_ns();
    measure("skipstop-14-side-2", 64, start, skipstop(14, 2), 0x647fc68b01d1f566);
    start = now_ns();
    measure("skipstop-14-side-3", 64, start, skipstop(14, 3), 0x3efb225209fb43b5);
    start = now_ns();
    measure("skipstop-14-side-5", 64, start, skipstop(14, 5), 0xf597001e4e9c803d);
    start = now_ns();
    measure("skipstop-14-side-11", 64, start, skipstop(14, 11), 0x26388e0b37d458ce);
    start = now_ns();
    measure("skipstop-23-side-2", 64, start, skipstop(23, 2), 0x247bd1318654afb8);
    start = now_ns();
    measure("skipstop-23-side-3", 64, start, skipstop(23, 3), 0x02fb1306d8c66144);
    start = now_ns();
    measure("skipstop-23-side-5", 64, start, skipstop(23, 5), 0x01766fa6d0fdfbb7);
    start = now_ns();
    measure("skipstop-23-side-11", 64, start, skipstop(23, 11), 0x84d11d58cd9ad81c);
    start = now_ns();
    measure("skipstop-32-side-2", 64, start, skipstop(32, 2), 0x9a119db876548e16);
    start = now_ns();
    measure("skipstop-32-side-3", 64, start, skipstop(32, 3), 0x0c7182994c0e14a0);
    start = now_ns();
    measure("skipstop-32-side-5", 64, start, skipstop(32, 5), 0xc4e84ffbfbed968f);
    start = now_ns();
    measure("skipstop-32-side-11", 64, start, skipstop(32, 11), 0x4f798183bdc2e7c4);
}
