#define _POSIX_C_SOURCE 200809L
#include "queenview.h"
#include "../timer.h"

static uint64_t queenview(unsigned n, unsigned density) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = queenview_sample(h, i, n, density);
    return h;
}

void bench_queenview(void) {
    uint64_t start;
    start = now_ns();
    measure("queenview-3-density-1", 64, start, queenview(3, 1), 0x1aa14abe1a3f1313);
    start = now_ns();
    measure("queenview-3-density-5", 64, start, queenview(3, 5), 0xb850a2e042c262f5);
    start = now_ns();
    measure("queenview-3-density-11", 64, start, queenview(3, 11), 0x4054cff936e81bff);
    start = now_ns();
    measure("queenview-3-density-15", 64, start, queenview(3, 15), 0x0e6f0a9eacf3ea7f);
    start = now_ns();
    measure("queenview-4-density-1", 64, start, queenview(4, 1), 0xf564699b674bf189);
    start = now_ns();
    measure("queenview-4-density-5", 64, start, queenview(4, 5), 0x8ecded2bca3d4321);
    start = now_ns();
    measure("queenview-4-density-11", 64, start, queenview(4, 11), 0x2c07e04a1b9cfc19);
    start = now_ns();
    measure("queenview-4-density-15", 64, start, queenview(4, 15), 0xb18f67d50482a559);
    start = now_ns();
    measure("queenview-6-density-1", 64, start, queenview(6, 1), 0xbb56e26b9c18b179);
    start = now_ns();
    measure("queenview-6-density-5", 64, start, queenview(6, 5), 0x293bb03b308c8cd1);
    start = now_ns();
    measure("queenview-6-density-11", 64, start, queenview(6, 11), 0x1bdf5084fe8b060f);
    start = now_ns();
    measure("queenview-6-density-15", 64, start, queenview(6, 15), 0xddd3cc30086178c1);
    start = now_ns();
    measure("queenview-8-density-1", 64, start, queenview(8, 1), 0x578926b70ce8c831);
    start = now_ns();
    measure("queenview-8-density-5", 64, start, queenview(8, 5), 0x04e518223c283091);
    start = now_ns();
    measure("queenview-8-density-11", 64, start, queenview(8, 11), 0x6960518171a2361f);
    start = now_ns();
    measure("queenview-8-density-15", 64, start, queenview(8, 15), 0x3a23e7497de0ad71);
}
