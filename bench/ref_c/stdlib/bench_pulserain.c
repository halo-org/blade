#define _POSIX_C_SOURCE 200809L
#include "pulserain.h"
#include "../timer.h"

static uint64_t pulserain(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulserain_sample(h, i, n, level);
    return h;
}

void bench_pulserain(void) {
    uint64_t start;
    start = now_ns();
    measure("pulserain-7-level-2", 64, start, pulserain(7, 2), 0x4b7438d348fa5532);
    start = now_ns();
    measure("pulserain-7-level-5", 64, start, pulserain(7, 5), 0x38667693f94447f7);
    start = now_ns();
    measure("pulserain-7-level-9", 64, start, pulserain(7, 9), 0x3cc22f5fd9529761);
    start = now_ns();
    measure("pulserain-7-level-14", 64, start, pulserain(7, 14), 0xf55c4e4e456ba2d7);
    start = now_ns();
    measure("pulserain-13-level-2", 64, start, pulserain(13, 2), 0xa35094add8a8116b);
    start = now_ns();
    measure("pulserain-13-level-5", 64, start, pulserain(13, 5), 0x868dbbef9022e32e);
    start = now_ns();
    measure("pulserain-13-level-9", 64, start, pulserain(13, 9), 0x2226e69c143b3250);
    start = now_ns();
    measure("pulserain-13-level-14", 64, start, pulserain(13, 14), 0xf4061f838f4aefe5);
    start = now_ns();
    measure("pulserain-20-level-2", 64, start, pulserain(20, 2), 0x532f7e6481a0d39b);
    start = now_ns();
    measure("pulserain-20-level-5", 64, start, pulserain(20, 5), 0x89833bc32ae607a2);
    start = now_ns();
    measure("pulserain-20-level-9", 64, start, pulserain(20, 9), 0x1bd6bd102ff26825);
    start = now_ns();
    measure("pulserain-20-level-14", 64, start, pulserain(20, 14), 0x78485b6148369e53);
    start = now_ns();
    measure("pulserain-32-level-2", 64, start, pulserain(32, 2), 0x43893971afae1b9d);
    start = now_ns();
    measure("pulserain-32-level-5", 64, start, pulserain(32, 5), 0x70c8586f860905ec);
    start = now_ns();
    measure("pulserain-32-level-9", 64, start, pulserain(32, 9), 0x7ae94b8a7b352200);
    start = now_ns();
    measure("pulserain-32-level-14", 64, start, pulserain(32, 14), 0x9ad32b5e3beeacc7);
}
