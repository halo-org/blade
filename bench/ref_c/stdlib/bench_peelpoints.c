#define _POSIX_C_SOURCE 200809L
#include "peelpoints.h"
#include "../timer.h"

static uint64_t peelpoints(unsigned n, unsigned side) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = peelpoints_sample(h, i, n, side);
    return h;
}

void bench_peelpoints(void) {
    uint64_t start;
    start = now_ns();
    measure("peelpoints-5-side-2", 64, start, peelpoints(5, 2), 0x61bac189cd9bc01a);
    start = now_ns();
    measure("peelpoints-5-side-3", 64, start, peelpoints(5, 3), 0x37d286a11801c040);
    start = now_ns();
    measure("peelpoints-5-side-5", 64, start, peelpoints(5, 5), 0x9f5324dd9ad6a619);
    start = now_ns();
    measure("peelpoints-5-side-11", 64, start, peelpoints(5, 11), 0x6ec95b477c40f1d0);
    start = now_ns();
    measure("peelpoints-11-side-2", 64, start, peelpoints(11, 2), 0x9e6f960765960386);
    start = now_ns();
    measure("peelpoints-11-side-3", 64, start, peelpoints(11, 3), 0x21191e8cb07bb0cb);
    start = now_ns();
    measure("peelpoints-11-side-5", 64, start, peelpoints(11, 5), 0x1a668b571b82ade9);
    start = now_ns();
    measure("peelpoints-11-side-11", 64, start, peelpoints(11, 11), 0x1aad6021c284e597);
    start = now_ns();
    measure("peelpoints-17-side-2", 64, start, peelpoints(17, 2), 0x46704be1fc480bc8);
    start = now_ns();
    measure("peelpoints-17-side-3", 64, start, peelpoints(17, 3), 0x0f5ed2536ed42ddf);
    start = now_ns();
    measure("peelpoints-17-side-5", 64, start, peelpoints(17, 5), 0xf03df7d0224678f0);
    start = now_ns();
    measure("peelpoints-17-side-11", 64, start, peelpoints(17, 11), 0x24451c85804b30e8);
    start = now_ns();
    measure("peelpoints-24-side-2", 64, start, peelpoints(24, 2), 0x35303fbe6b2fe3c3);
    start = now_ns();
    measure("peelpoints-24-side-3", 64, start, peelpoints(24, 3), 0xab13bbb0b1529340);
    start = now_ns();
    measure("peelpoints-24-side-5", 64, start, peelpoints(24, 5), 0x58f2154fd49867c6);
    start = now_ns();
    measure("peelpoints-24-side-11", 64, start, peelpoints(24, 11), 0xc4dd269e8a6b6f91);
}
