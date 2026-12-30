#define _POSIX_C_SOURCE 200809L
#include "codeways.h"
#include "../timer.h"

static uint64_t codeways(unsigned n, unsigned kinds) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = codeways_sample(h, i, n, kinds);
    return h;
}

void bench_codeways(void) {
    uint64_t start;
    start = now_ns();
    measure("codeways-6-kinds-2", 64, start, codeways(6, 2), 0xdb3d01445356a49c);
    start = now_ns();
    measure("codeways-6-kinds-3", 64, start, codeways(6, 3), 0xf3195008f52e2203);
    start = now_ns();
    measure("codeways-6-kinds-6", 64, start, codeways(6, 6), 0x28e406375fb7b3e3);
    start = now_ns();
    measure("codeways-6-kinds-10", 64, start, codeways(6, 10), 0x47064e5fec047b07);
    start = now_ns();
    measure("codeways-15-kinds-2", 64, start, codeways(15, 2), 0xcb30117b43e83bc4);
    start = now_ns();
    measure("codeways-15-kinds-3", 64, start, codeways(15, 3), 0x7d43d105375ac45b);
    start = now_ns();
    measure("codeways-15-kinds-6", 64, start, codeways(15, 6), 0x206f4d87896b8ead);
    start = now_ns();
    measure("codeways-15-kinds-10", 64, start, codeways(15, 10), 0xc4e0198c9033028e);
    start = now_ns();
    measure("codeways-39-kinds-2", 64, start, codeways(39, 2), 0x62660dec6f07155f);
    start = now_ns();
    measure("codeways-39-kinds-3", 64, start, codeways(39, 3), 0x1e18bbc3f0e3ccdf);
    start = now_ns();
    measure("codeways-39-kinds-6", 64, start, codeways(39, 6), 0x997661a7bc36b269);
    start = now_ns();
    measure("codeways-39-kinds-10", 64, start, codeways(39, 10), 0xecbef8f2876f1bc7);
    start = now_ns();
    measure("codeways-64-kinds-2", 64, start, codeways(64, 2), 0xdd97baa1dafd9b53);
    start = now_ns();
    measure("codeways-64-kinds-3", 64, start, codeways(64, 3), 0xa60f9f740b394ba9);
    start = now_ns();
    measure("codeways-64-kinds-6", 64, start, codeways(64, 6), 0xda0fe4cc6f5935b);
    start = now_ns();
    measure("codeways-64-kinds-10", 64, start, codeways(64, 10), 0x85587ed735221a1f);
}
