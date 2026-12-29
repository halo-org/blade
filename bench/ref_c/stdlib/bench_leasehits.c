#define _POSIX_C_SOURCE 200809L
#include "leasehits.h"
#include "../timer.h"

static uint64_t leasehits(unsigned width, unsigned extra) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = leasehits_sample(h, i, width, extra);
    return h;
}

void bench_leasehits(void) {
    uint64_t start;
    start = now_ns();
    measure("lru-3-extra-0", 64, start, leasehits(3, 0), 0xb436361708272c8d);
    start = now_ns();
    measure("lru-3-extra-1", 64, start, leasehits(3, 1), 0x6f23c6efdaffaea1);
    start = now_ns();
    measure("lru-3-extra-2", 64, start, leasehits(3, 2), 0xaea19a69097c783f);
    start = now_ns();
    measure("lru-3-extra-17", 64, start, leasehits(3, 17), 0xd0dca2234bca2991);
    start = now_ns();
    measure("lru-7-extra-0", 64, start, leasehits(7, 0), 0xe1a6dc7bd86fc706);
    start = now_ns();
    measure("lru-7-extra-1", 64, start, leasehits(7, 1), 0xf9c3bab241e06b81);
    start = now_ns();
    measure("lru-7-extra-2", 64, start, leasehits(7, 2), 0x5f3a8473294a065d);
    start = now_ns();
    measure("lru-7-extra-17", 64, start, leasehits(7, 17), 0xe0db23466716fb79);
    start = now_ns();
    measure("lru-31-extra-0", 64, start, leasehits(31, 0), 0x335693187c385374);
    start = now_ns();
    measure("lru-31-extra-1", 64, start, leasehits(31, 1), 0x2f41297c074dc241);
    start = now_ns();
    measure("lru-31-extra-2", 64, start, leasehits(31, 2), 0xa4cfbd20d4a4a9a1);
    start = now_ns();
    measure("lru-31-extra-17", 64, start, leasehits(31, 17), 0xf7f5889edceda439);
    start = now_ns();
    measure("lru-64-extra-0", 64, start, leasehits(64, 0), 0x2a38d0e6d039b689);
    start = now_ns();
    measure("lru-64-extra-1", 64, start, leasehits(64, 1), 0x11b3623bfc6bec84);
    start = now_ns();
    measure("lru-64-extra-2", 64, start, leasehits(64, 2), 0x3f5ac0f0f7c1f9d3);
    start = now_ns();
    measure("lru-64-extra-17", 64, start, leasehits(64, 17), 0xa6747ac4c6fd06ce);
}
