#define _POSIX_C_SOURCE 200809L
#include "pulsebursts.h"
#include "../timer.h"

static uint64_t pulsebursts(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsebursts_sample(h, i, n, level);
    return h;
}

void bench_pulsebursts(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsebursts-6-level-1", 64, start, pulsebursts(6, 1), 0xc9150d9e1d303b41);
    start = now_ns();
    measure("pulsebursts-6-level-4", 64, start, pulsebursts(6, 4), 0x29e2521c90669047);
    start = now_ns();
    measure("pulsebursts-6-level-10", 64, start, pulsebursts(6, 10), 0x50eab94759edbcdb);
    start = now_ns();
    measure("pulsebursts-6-level-15", 64, start, pulsebursts(6, 15), 0xb8ab17d91ff8ce78);
    start = now_ns();
    measure("pulsebursts-11-level-1", 64, start, pulsebursts(11, 1), 0xafc10a8d3c9239e1);
    start = now_ns();
    measure("pulsebursts-11-level-4", 64, start, pulsebursts(11, 4), 0x8984d2b406a31f99);
    start = now_ns();
    measure("pulsebursts-11-level-10", 64, start, pulsebursts(11, 10), 0x9f8c672b346a4ea0);
    start = now_ns();
    measure("pulsebursts-11-level-15", 64, start, pulsebursts(11, 15), 0x9e6a2c436ea01282);
    start = now_ns();
    measure("pulsebursts-19-level-1", 64, start, pulsebursts(19, 1), 0xf1b67c7bc56f146c);
    start = now_ns();
    measure("pulsebursts-19-level-4", 64, start, pulsebursts(19, 4), 0x21f0513d20dafaab);
    start = now_ns();
    measure("pulsebursts-19-level-10", 64, start, pulsebursts(19, 10), 0xa6639703574dc342);
    start = now_ns();
    measure("pulsebursts-19-level-15", 64, start, pulsebursts(19, 15), 0xf2304a1b1e768a88);
    start = now_ns();
    measure("pulsebursts-32-level-1", 64, start, pulsebursts(32, 1), 0x3f03f57d1daf5679);
    start = now_ns();
    measure("pulsebursts-32-level-4", 64, start, pulsebursts(32, 4), 0x0d766f39038569a2);
    start = now_ns();
    measure("pulsebursts-32-level-10", 64, start, pulsebursts(32, 10), 0x15dc56987aecdd01);
    start = now_ns();
    measure("pulsebursts-32-level-15", 64, start, pulsebursts(32, 15), 0xd30318c8a60424a4);
}
