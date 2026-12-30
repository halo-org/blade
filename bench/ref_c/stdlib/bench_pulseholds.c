#define _POSIX_C_SOURCE 200809L
#include "pulseholds.h"
#include "../timer.h"

static uint64_t pulseholds(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulseholds_sample(h, i, n, level);
    return h;
}

void bench_pulseholds(void) {
    uint64_t start;
    start = now_ns();
    measure("pulseholds-7-level-2", 64, start, pulseholds(7, 2), 0x103d59128ad31d6b);
    start = now_ns();
    measure("pulseholds-7-level-5", 64, start, pulseholds(7, 5), 0xda1e5f0e6dccaea7);
    start = now_ns();
    measure("pulseholds-7-level-9", 64, start, pulseholds(7, 9), 0xc655a7082332133b);
    start = now_ns();
    measure("pulseholds-7-level-14", 64, start, pulseholds(7, 14), 0x7097d2163a3d39d0);
    start = now_ns();
    measure("pulseholds-13-level-2", 64, start, pulseholds(13, 2), 0x693f66ccd3a0e910);
    start = now_ns();
    measure("pulseholds-13-level-5", 64, start, pulseholds(13, 5), 0xd935f39fbe1df1c4);
    start = now_ns();
    measure("pulseholds-13-level-9", 64, start, pulseholds(13, 9), 0x7c631b016175e93a);
    start = now_ns();
    measure("pulseholds-13-level-14", 64, start, pulseholds(13, 14), 0x2373c60087c6e331);
    start = now_ns();
    measure("pulseholds-20-level-2", 64, start, pulseholds(20, 2), 0xf735aa6b313ff022);
    start = now_ns();
    measure("pulseholds-20-level-5", 64, start, pulseholds(20, 5), 0x0614601a007b1e4b);
    start = now_ns();
    measure("pulseholds-20-level-9", 64, start, pulseholds(20, 9), 0x1d149e014f80e66a);
    start = now_ns();
    measure("pulseholds-20-level-14", 64, start, pulseholds(20, 14), 0xb8e6f57e06e8c9bd);
    start = now_ns();
    measure("pulseholds-32-level-2", 64, start, pulseholds(32, 2), 0x43eda8db224f4a5f);
    start = now_ns();
    measure("pulseholds-32-level-5", 64, start, pulseholds(32, 5), 0x0cf9a48c77a891c3);
    start = now_ns();
    measure("pulseholds-32-level-9", 64, start, pulseholds(32, 9), 0x320c59218c67b645);
    start = now_ns();
    measure("pulseholds-32-level-14", 64, start, pulseholds(32, 14), 0xd1a73efc2a357a8f);
}
