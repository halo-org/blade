#define _POSIX_C_SOURCE 200809L
#include "pulseways.h"
#include "../timer.h"

static uint64_t pulseways(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulseways_sample(h, i, n, level);
    return h;
}

void bench_pulseways(void) {
    uint64_t start;
    start = now_ns();
    measure("pulseways-7-level-2", 64, start, pulseways(7, 2), 0xb93a21582d45703d);
    start = now_ns();
    measure("pulseways-7-level-5", 64, start, pulseways(7, 5), 0xe6fcabb157e854df);
    start = now_ns();
    measure("pulseways-7-level-9", 64, start, pulseways(7, 9), 0x14dc639b1ce4f54b);
    start = now_ns();
    measure("pulseways-7-level-14", 64, start, pulseways(7, 14), 0x4feebfc01a3ef889);
    start = now_ns();
    measure("pulseways-13-level-2", 64, start, pulseways(13, 2), 0xa506e791b82c9d64);
    start = now_ns();
    measure("pulseways-13-level-5", 64, start, pulseways(13, 5), 0x8750f0381985da89);
    start = now_ns();
    measure("pulseways-13-level-9", 64, start, pulseways(13, 9), 0xcf1f9d53b2c1adbc);
    start = now_ns();
    measure("pulseways-13-level-14", 64, start, pulseways(13, 14), 0x2f65c5001295b238);
    start = now_ns();
    measure("pulseways-20-level-2", 64, start, pulseways(20, 2), 0x1948f013181cda1e);
    start = now_ns();
    measure("pulseways-20-level-5", 64, start, pulseways(20, 5), 0xc3ccba7af3197f7e);
    start = now_ns();
    measure("pulseways-20-level-9", 64, start, pulseways(20, 9), 0x289131bd08ade58b);
    start = now_ns();
    measure("pulseways-20-level-14", 64, start, pulseways(20, 14), 0x8cc5e77ebb3ff916);
    start = now_ns();
    measure("pulseways-32-level-2", 64, start, pulseways(32, 2), 0x30b0081568ea2359);
    start = now_ns();
    measure("pulseways-32-level-5", 64, start, pulseways(32, 5), 0xf85c7d946b8533e8);
    start = now_ns();
    measure("pulseways-32-level-9", 64, start, pulseways(32, 9), 0x78e20ba3ff04a857);
    start = now_ns();
    measure("pulseways-32-level-14", 64, start, pulseways(32, 14), 0xa85eba07eceb3865);
}
