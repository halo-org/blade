#define _POSIX_C_SOURCE 200809L
#include "pulsecover.h"
#include "../timer.h"

static uint64_t pulsecover(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsecover_sample(h, i, n, level);
    return h;
}

void bench_pulsecover(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsecover-7-level-2", 64, start, pulsecover(7, 2), 0x9e5028c4cdb17ed0);
    start = now_ns();
    measure("pulsecover-7-level-5", 64, start, pulsecover(7, 5), 0xaeb3a6794da4bc33);
    start = now_ns();
    measure("pulsecover-7-level-9", 64, start, pulsecover(7, 9), 0xd221c589ab06b2d3);
    start = now_ns();
    measure("pulsecover-7-level-14", 64, start, pulsecover(7, 14), 0x8d2bd89ec54fec85);
    start = now_ns();
    measure("pulsecover-13-level-2", 64, start, pulsecover(13, 2), 0x9d9692ce04e3add8);
    start = now_ns();
    measure("pulsecover-13-level-5", 64, start, pulsecover(13, 5), 0xf78ade50c797e69e);
    start = now_ns();
    measure("pulsecover-13-level-9", 64, start, pulsecover(13, 9), 0xedbfde5bb8b025ba);
    start = now_ns();
    measure("pulsecover-13-level-14", 64, start, pulsecover(13, 14), 0xb1c81d733e7bb5a4);
    start = now_ns();
    measure("pulsecover-20-level-2", 64, start, pulsecover(20, 2), 0x6af2d56a7f5d3b14);
    start = now_ns();
    measure("pulsecover-20-level-5", 64, start, pulsecover(20, 5), 0x593103988f872451);
    start = now_ns();
    measure("pulsecover-20-level-9", 64, start, pulsecover(20, 9), 0xb217818daeee317c);
    start = now_ns();
    measure("pulsecover-20-level-14", 64, start, pulsecover(20, 14), 0xee9cd590bcfa03a1);
    start = now_ns();
    measure("pulsecover-32-level-2", 64, start, pulsecover(32, 2), 0x08e0f42c5decc072);
    start = now_ns();
    measure("pulsecover-32-level-5", 64, start, pulsecover(32, 5), 0x7a32e6b1565a00a9);
    start = now_ns();
    measure("pulsecover-32-level-9", 64, start, pulsecover(32, 9), 0xa2d1ded796f9cf8f);
    start = now_ns();
    measure("pulsecover-32-level-14", 64, start, pulsecover(32, 14), 0x66cdbdc8f37f7b6b);
}
