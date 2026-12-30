#define _POSIX_C_SOURCE 200809L
#include "pulsepaths.h"
#include "../timer.h"

static uint64_t pulsepaths(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsepaths_sample(h, i, n, level);
    return h;
}

void bench_pulsepaths(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsepaths-7-level-2", 64, start, pulsepaths(7, 2), 0x2bb33fac672ed055);
    start = now_ns();
    measure("pulsepaths-7-level-5", 64, start, pulsepaths(7, 5), 0x09eff5748a17c7ba);
    start = now_ns();
    measure("pulsepaths-7-level-9", 64, start, pulsepaths(7, 9), 0x6acca55199faf5b5);
    start = now_ns();
    measure("pulsepaths-7-level-14", 64, start, pulsepaths(7, 14), 0x74f615c7135fcea9);
    start = now_ns();
    measure("pulsepaths-13-level-2", 64, start, pulsepaths(13, 2), 0xefdfb02dce8a37d1);
    start = now_ns();
    measure("pulsepaths-13-level-5", 64, start, pulsepaths(13, 5), 0x1c35b8919cf9f5da);
    start = now_ns();
    measure("pulsepaths-13-level-9", 64, start, pulsepaths(13, 9), 0x2d31f2c6cb4d3cc3);
    start = now_ns();
    measure("pulsepaths-13-level-14", 64, start, pulsepaths(13, 14), 0x5ef81dce8528c683);
    start = now_ns();
    measure("pulsepaths-20-level-2", 64, start, pulsepaths(20, 2), 0x54d870c69f241cea);
    start = now_ns();
    measure("pulsepaths-20-level-5", 64, start, pulsepaths(20, 5), 0x99ca3d3f2d1d309d);
    start = now_ns();
    measure("pulsepaths-20-level-9", 64, start, pulsepaths(20, 9), 0x25afdafc435c142c);
    start = now_ns();
    measure("pulsepaths-20-level-14", 64, start, pulsepaths(20, 14), 0xc2c91cef066d50c2);
    start = now_ns();
    measure("pulsepaths-32-level-2", 64, start, pulsepaths(32, 2), 0xee3547053a3b31f6);
    start = now_ns();
    measure("pulsepaths-32-level-5", 64, start, pulsepaths(32, 5), 0x6041ed6c43cae6e4);
    start = now_ns();
    measure("pulsepaths-32-level-9", 64, start, pulsepaths(32, 9), 0xed847f976bf341ca);
    start = now_ns();
    measure("pulsepaths-32-level-14", 64, start, pulsepaths(32, 14), 0x17fdb8a26805ebea);
}
