#define _POSIX_C_SOURCE 200809L
#include "timejoins.h"
#include "../timer.h"

static uint64_t timejoins(unsigned n, unsigned step) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i)
        h = timejoins_sample(h, i, n, step);
    return h;
}

void bench_timejoins(void) {
    uint64_t start;
    start = now_ns();
    measure("nearest-3-step-1", 128, start, timejoins(3, 1), 0x973414c2210a8481);
    start = now_ns();
    measure("nearest-3-step-2", 128, start, timejoins(3, 2), 0x4340d5d3dd014aa1);
    start = now_ns();
    measure("nearest-3-step-5", 128, start, timejoins(3, 5), 0x204a291a22616170);
    start = now_ns();
    measure("nearest-3-step-32", 128, start, timejoins(3, 32), 0xac6d8fa280f05d91);
    start = now_ns();
    measure("nearest-8-step-1", 128, start, timejoins(8, 1), 0xa21c0c4707816501);
    start = now_ns();
    measure("nearest-8-step-2", 128, start, timejoins(8, 2), 0x95fb9cbb02efc0fd);
    start = now_ns();
    measure("nearest-8-step-5", 128, start, timejoins(8, 5), 0x9fe7830826cc1a75);
    start = now_ns();
    measure("nearest-8-step-32", 128, start, timejoins(8, 32), 0x7351ceaae31db851);
    start = now_ns();
    measure("nearest-31-step-1", 128, start, timejoins(31, 1), 0x32a7523646b3b191);
    start = now_ns();
    measure("nearest-31-step-2", 128, start, timejoins(31, 2), 0x2e95b687a7d6fc3c);
    start = now_ns();
    measure("nearest-31-step-5", 128, start, timejoins(31, 5), 0x6fd24c2b9250c186);
    start = now_ns();
    measure("nearest-31-step-32", 128, start, timejoins(31, 32), 0x5954693325c13e82);
    start = now_ns();
    measure("nearest-64-step-1", 128, start, timejoins(64, 1), 0x5af72ab6529d8396);
    start = now_ns();
    measure("nearest-64-step-2", 128, start, timejoins(64, 2), 0x84e080e8c7fc7b77);
    start = now_ns();
    measure("nearest-64-step-5", 128, start, timejoins(64, 5), 0x9bc98fffc025bf72);
    start = now_ns();
    measure("nearest-64-step-32", 128, start, timejoins(64, 32), 0x2ad03775aeb23c56);
}
