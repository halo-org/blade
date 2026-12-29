#define _POSIX_C_SOURCE 200809L
#include "ballots.h"
#include "../timer.h"

static uint64_t ballots(uint64_t x, uint64_t y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) h = ballots_sample(h, i, x, y);
    return h;
}

void bench_ballots(void) {
    uint64_t start;
    start = now_ns();
    measure("vote-1-term-1", 128, start, ballots(1, 1), 0xbe67bf67ccb79901);
    start = now_ns();
    measure("vote-1-term-2", 128, start, ballots(1, 2), 0x2dec070a1f824b01);
    start = now_ns();
    measure("vote-1-term-3", 128, start, ballots(1, 3), 0xa00465ae6ca39101);
    start = now_ns();
    measure("vote-1-term-max", 128, start, ballots(1, UINT64_MAX), 0xacbd60e6bab31501);
    start = now_ns();
    measure("vote-2-term-1", 128, start, ballots(2, 1), 0xd9709f6c7abe0d9a);
    start = now_ns();
    measure("vote-2-term-2", 128, start, ballots(2, 2), 0xd5791ad7c9244a96);
    start = now_ns();
    measure("vote-2-term-3", 128, start, ballots(2, 3), 0xc74252f8c854b80e);
    start = now_ns();
    measure("vote-2-term-max", 128, start, ballots(2, UINT64_MAX), 0xc9e36d19943fa93e);
    start = now_ns();
    measure("vote-8-term-1", 128, start, ballots(8, 1), 0xe0001178e7434456);
    start = now_ns();
    measure("vote-8-term-2", 128, start, ballots(8, 2), 0x6522b4227485d5ce);
    start = now_ns();
    measure("vote-8-term-3", 128, start, ballots(8, 3), 0x2ac4d3d30705a9fe);
    start = now_ns();
    measure("vote-8-term-max", 128, start, ballots(8, UINT64_MAX), 0x99e5a9d7f913328e);
    start = now_ns();
    measure("vote-32-term-1", 128, start, ballots(32, 1), 0x4c77f12209becc01);
    start = now_ns();
    measure("vote-32-term-2", 128, start, ballots(32, 2), 0x6a4ba8603ba69acd);
    start = now_ns();
    measure("vote-32-term-3", 128, start, ballots(32, 3), 0x96aa8decf0147dc1);
    start = now_ns();
    measure("vote-32-term-max", 128, start, ballots(32, UINT64_MAX), 0xa89261db0ea70269);
}
