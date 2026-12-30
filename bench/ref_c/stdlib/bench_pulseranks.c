#define _POSIX_C_SOURCE 200809L
#include "pulseranks.h"
#include "../timer.h"

static uint64_t pulseranks(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulseranks_sample(h, i, n, level);
    return h;
}

void bench_pulseranks(void) {
    uint64_t start;
    start = now_ns();
    measure("pulseranks-7-level-2", 64, start, pulseranks(7, 2), 0x36e8b674e55784bf);
    start = now_ns();
    measure("pulseranks-7-level-5", 64, start, pulseranks(7, 5), 0xc05831e3f40f2d45);
    start = now_ns();
    measure("pulseranks-7-level-9", 64, start, pulseranks(7, 9), 0x7d3776c35d1a1b2c);
    start = now_ns();
    measure("pulseranks-7-level-14", 64, start, pulseranks(7, 14), 0xe481c85816e710a8);
    start = now_ns();
    measure("pulseranks-13-level-2", 64, start, pulseranks(13, 2), 0xb396277e3599297d);
    start = now_ns();
    measure("pulseranks-13-level-5", 64, start, pulseranks(13, 5), 0x4a29d801a72280a0);
    start = now_ns();
    measure("pulseranks-13-level-9", 64, start, pulseranks(13, 9), 0x93a90948f21341d9);
    start = now_ns();
    measure("pulseranks-13-level-14", 64, start, pulseranks(13, 14), 0x52cc5a37f13f6fff);
    start = now_ns();
    measure("pulseranks-20-level-2", 64, start, pulseranks(20, 2), 0xdf176693e3b841e0);
    start = now_ns();
    measure("pulseranks-20-level-5", 64, start, pulseranks(20, 5), 0x86459fc984f65158);
    start = now_ns();
    measure("pulseranks-20-level-9", 64, start, pulseranks(20, 9), 0x729b26945c0535f2);
    start = now_ns();
    measure("pulseranks-20-level-14", 64, start, pulseranks(20, 14), 0xccb56501e8204898);
    start = now_ns();
    measure("pulseranks-32-level-2", 64, start, pulseranks(32, 2), 0x64fc0452c8a6659c);
    start = now_ns();
    measure("pulseranks-32-level-5", 64, start, pulseranks(32, 5), 0xca8d0075badd15fe);
    start = now_ns();
    measure("pulseranks-32-level-9", 64, start, pulseranks(32, 9), 0xcb9af4cdf67ba6e9);
    start = now_ns();
    measure("pulseranks-32-level-14", 64, start, pulseranks(32, 14), 0xaeaaec381da464c9);
}
