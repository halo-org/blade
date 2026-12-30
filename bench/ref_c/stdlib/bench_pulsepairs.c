#define _POSIX_C_SOURCE 200809L
#include "pulsepairs.h"
#include "../timer.h"

static uint64_t pulsepairs(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsepairs_sample(h, i, n, level);
    return h;
}

void bench_pulsepairs(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsepairs-7-level-2", 64, start, pulsepairs(7, 2), 0x799c3188e7ebfe28);
    start = now_ns();
    measure("pulsepairs-7-level-5", 64, start, pulsepairs(7, 5), 0xb36f8f0354d3d919);
    start = now_ns();
    measure("pulsepairs-7-level-9", 64, start, pulsepairs(7, 9), 0x06684115b8311d80);
    start = now_ns();
    measure("pulsepairs-7-level-14", 64, start, pulsepairs(7, 14), 0x0e7b65599e2c4cbc);
    start = now_ns();
    measure("pulsepairs-13-level-2", 64, start, pulsepairs(13, 2), 0xbf33c6b10bb58721);
    start = now_ns();
    measure("pulsepairs-13-level-5", 64, start, pulsepairs(13, 5), 0x27c657402d434372);
    start = now_ns();
    measure("pulsepairs-13-level-9", 64, start, pulsepairs(13, 9), 0x783f886ba4605bc1);
    start = now_ns();
    measure("pulsepairs-13-level-14", 64, start, pulsepairs(13, 14), 0xbf95cfee0c3ab345);
    start = now_ns();
    measure("pulsepairs-20-level-2", 64, start, pulsepairs(20, 2), 0x29865aa98389fd9c);
    start = now_ns();
    measure("pulsepairs-20-level-5", 64, start, pulsepairs(20, 5), 0xc0d89cb046934142);
    start = now_ns();
    measure("pulsepairs-20-level-9", 64, start, pulsepairs(20, 9), 0xb06b6f4cd7d15716);
    start = now_ns();
    measure("pulsepairs-20-level-14", 64, start, pulsepairs(20, 14), 0xf324d28d6e8f6d24);
    start = now_ns();
    measure("pulsepairs-32-level-2", 64, start, pulsepairs(32, 2), 0x60e45b9cf0d17a04);
    start = now_ns();
    measure("pulsepairs-32-level-5", 64, start, pulsepairs(32, 5), 0x33d739c514903788);
    start = now_ns();
    measure("pulsepairs-32-level-9", 64, start, pulsepairs(32, 9), 0x37a89ff5af12730d);
    start = now_ns();
    measure("pulsepairs-32-level-14", 64, start, pulsepairs(32, 14), 0x215a874484e699ed);
}
