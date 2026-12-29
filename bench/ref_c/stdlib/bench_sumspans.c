#define _POSIX_C_SOURCE 200809L
#include "sumspans.h"
#include "../timer.h"

static uint64_t sumspans(unsigned n, unsigned target) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = sumspans_sample(h, i, n, target);
    return h;
}

void bench_sumspans(void) {
    uint64_t start;
    start = now_ns();
    measure("sumspans-12-target-0", 64, start, sumspans(12, 0), 0x2e530bed488e3c9);
    start = now_ns();
    measure("sumspans-12-target-2", 64, start, sumspans(12, 2), 0xebd525b4c9a7d0d9);
    start = now_ns();
    measure("sumspans-12-target-7", 64, start, sumspans(12, 7), 0xcb2f1d49b4fb649);
    start = now_ns();
    measure("sumspans-12-target-13", 64, start, sumspans(12, 13), 0x93b1b79d8c9a89eb);
    start = now_ns();
    measure("sumspans-24-target-0", 64, start, sumspans(24, 0), 0xd4dc612f30c00fe0);
    start = now_ns();
    measure("sumspans-24-target-2", 64, start, sumspans(24, 2), 0xddedcf355020b32c);
    start = now_ns();
    measure("sumspans-24-target-7", 64, start, sumspans(24, 7), 0xb89c012c259e3956);
    start = now_ns();
    measure("sumspans-24-target-13", 64, start, sumspans(24, 13), 0x87dd026d7a4fa678);
    start = now_ns();
    measure("sumspans-47-target-0", 64, start, sumspans(47, 0), 0x3de3bacc77fee69c);
    start = now_ns();
    measure("sumspans-47-target-2", 64, start, sumspans(47, 2), 0x115ca02a55ffea70);
    start = now_ns();
    measure("sumspans-47-target-7", 64, start, sumspans(47, 7), 0x96a29edc39f3936e);
    start = now_ns();
    measure("sumspans-47-target-13", 64, start, sumspans(47, 13), 0x5e9f3df35506a45c);
    start = now_ns();
    measure("sumspans-64-target-0", 64, start, sumspans(64, 0), 0x9a9f4c56bcdfc542);
    start = now_ns();
    measure("sumspans-64-target-2", 64, start, sumspans(64, 2), 0x5b5de733d227a9ee);
    start = now_ns();
    measure("sumspans-64-target-7", 64, start, sumspans(64, 7), 0xd97eb061cf31bb4e);
    start = now_ns();
    measure("sumspans-64-target-13", 64, start, sumspans(64, 13), 0x7027253cb3e71962);
}
