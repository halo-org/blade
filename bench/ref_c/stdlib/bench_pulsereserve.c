#define _POSIX_C_SOURCE 200809L
#include "pulsereserve.h"
#include "../timer.h"

static uint64_t pulsereserve(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsereserve_sample(h, i, n, level);
    return h;
}

void bench_pulsereserve(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsereserve-7-level-2", 64, start, pulsereserve(7, 2), 0x93bb97d378a42a0b);
    start = now_ns();
    measure("pulsereserve-7-level-5", 64, start, pulsereserve(7, 5), 0x52f82d5a80b1acee);
    start = now_ns();
    measure("pulsereserve-7-level-9", 64, start, pulsereserve(7, 9), 0x198950a82e08ebfa);
    start = now_ns();
    measure("pulsereserve-7-level-14", 64, start, pulsereserve(7, 14), 0x9ef73de0014d0367);
    start = now_ns();
    measure("pulsereserve-13-level-2", 64, start, pulsereserve(13, 2), 0x6ab363810db928d5);
    start = now_ns();
    measure("pulsereserve-13-level-5", 64, start, pulsereserve(13, 5), 0xe5a2794a1cb14519);
    start = now_ns();
    measure("pulsereserve-13-level-9", 64, start, pulsereserve(13, 9), 0x29b8d74bd7dd32ab);
    start = now_ns();
    measure("pulsereserve-13-level-14", 64, start, pulsereserve(13, 14), 0xcf4346fb245d77a9);
    start = now_ns();
    measure("pulsereserve-20-level-2", 64, start, pulsereserve(20, 2), 0x4cc7d54309be1bb0);
    start = now_ns();
    measure("pulsereserve-20-level-5", 64, start, pulsereserve(20, 5), 0x08968f6cbb2dbc11);
    start = now_ns();
    measure("pulsereserve-20-level-9", 64, start, pulsereserve(20, 9), 0xf3969e037fa7d78d);
    start = now_ns();
    measure("pulsereserve-20-level-14", 64, start, pulsereserve(20, 14), 0x4dbdb7b88d4215ff);
    start = now_ns();
    measure("pulsereserve-32-level-2", 64, start, pulsereserve(32, 2), 0x1ab78a9c160cbdf8);
    start = now_ns();
    measure("pulsereserve-32-level-5", 64, start, pulsereserve(32, 5), 0xf31f9231433a345f);
    start = now_ns();
    measure("pulsereserve-32-level-9", 64, start, pulsereserve(32, 9), 0xfc316942e7ef0129);
    start = now_ns();
    measure("pulsereserve-32-level-14", 64, start, pulsereserve(32, 14), 0x1eb54e01437ddcc6);
}
