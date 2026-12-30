#define _POSIX_C_SOURCE 200809L
#include "rollcost.h"
#include "../timer.h"

static uint64_t rollcost(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = rollcost_sample(h, i, n, reach);
    return h;
}

void bench_rollcost(void) {
    uint64_t start;
    start = now_ns();
    measure("rollcost-8-reach-4", 64, start, rollcost(8, 4), 0x0f85ef263b0ec9d1);
    start = now_ns();
    measure("rollcost-8-reach-5", 64, start, rollcost(8, 5), 0x4818e231b6c9cc14);
    start = now_ns();
    measure("rollcost-8-reach-6", 64, start, rollcost(8, 6), 0xec74210c42e17f6d);
    start = now_ns();
    measure("rollcost-8-reach-8", 64, start, rollcost(8, 8), 0x9938196a93360f34);
    start = now_ns();
    measure("rollcost-13-reach-4", 64, start, rollcost(13, 4), 0x9ac525a542fbf62b);
    start = now_ns();
    measure("rollcost-13-reach-5", 64, start, rollcost(13, 5), 0x0da61b9f176bd2eb);
    start = now_ns();
    measure("rollcost-13-reach-6", 64, start, rollcost(13, 6), 0x53f52e6afb9c4f6b);
    start = now_ns();
    measure("rollcost-13-reach-8", 64, start, rollcost(13, 8), 0x1137010d40807c14);
    start = now_ns();
    measure("rollcost-21-reach-4", 64, start, rollcost(21, 4), 0x552c9265ed40fcc5);
    start = now_ns();
    measure("rollcost-21-reach-5", 64, start, rollcost(21, 5), 0x4fe38bae382718c0);
    start = now_ns();
    measure("rollcost-21-reach-6", 64, start, rollcost(21, 6), 0x4e61eab0aad138b4);
    start = now_ns();
    measure("rollcost-21-reach-8", 64, start, rollcost(21, 8), 0xbe5ac62fbe14ddf3);
    start = now_ns();
    measure("rollcost-32-reach-4", 64, start, rollcost(32, 4), 0xa7f32fa117ab50ea);
    start = now_ns();
    measure("rollcost-32-reach-5", 64, start, rollcost(32, 5), 0xc08c3d73c91595c8);
    start = now_ns();
    measure("rollcost-32-reach-6", 64, start, rollcost(32, 6), 0xae51b95259efee7b);
    start = now_ns();
    measure("rollcost-32-reach-8", 64, start, rollcost(32, 8), 0xd14371a63c4bad0c);
}
