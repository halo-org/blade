#define _POSIX_C_SOURCE 200809L
#include "midpairs.h"
#include "../timer.h"

static uint64_t midpairs(unsigned n, unsigned side) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = midpairs_sample(h, i, n, side);
    return h;
}

void bench_midpairs(void) {
    uint64_t start;
    start = now_ns();
    measure("midpairs-4-side-2", 64, start, midpairs(4, 2), 0x4889563838cebaf4);
    start = now_ns();
    measure("midpairs-4-side-3", 64, start, midpairs(4, 3), 0x48645f2a1ef26d96);
    start = now_ns();
    measure("midpairs-4-side-5", 64, start, midpairs(4, 5), 0x5e6ed8a1a8dc9658);
    start = now_ns();
    measure("midpairs-4-side-11", 64, start, midpairs(4, 11), 0x8b6ba68bcc75ee26);
    start = now_ns();
    measure("midpairs-8-side-2", 64, start, midpairs(8, 2), 0x990dd08a75dae79e);
    start = now_ns();
    measure("midpairs-8-side-3", 64, start, midpairs(8, 3), 0xa289b5f51c54ab1f);
    start = now_ns();
    measure("midpairs-8-side-5", 64, start, midpairs(8, 5), 0xbbed3f2e65d7c5be);
    start = now_ns();
    measure("midpairs-8-side-11", 64, start, midpairs(8, 11), 0x27306cb0e542d2d6);
    start = now_ns();
    measure("midpairs-12-side-2", 64, start, midpairs(12, 2), 0xbccafadcdf51bd70);
    start = now_ns();
    measure("midpairs-12-side-3", 64, start, midpairs(12, 3), 0x2c48a95aec285f09);
    start = now_ns();
    measure("midpairs-12-side-5", 64, start, midpairs(12, 5), 0xbdd6bd4d88754bbb);
    start = now_ns();
    measure("midpairs-12-side-11", 64, start, midpairs(12, 11), 0x366551cb4f493432);
    start = now_ns();
    measure("midpairs-16-side-2", 64, start, midpairs(16, 2), 0x6215a7b736b24d46);
    start = now_ns();
    measure("midpairs-16-side-3", 64, start, midpairs(16, 3), 0xc6a1963a710cd74d);
    start = now_ns();
    measure("midpairs-16-side-5", 64, start, midpairs(16, 5), 0xdd57c022b71a0d4d);
    start = now_ns();
    measure("midpairs-16-side-11", 64, start, midpairs(16, 11), 0xee9023eb757e5284);
}
