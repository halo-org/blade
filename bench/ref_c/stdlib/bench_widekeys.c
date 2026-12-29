#define _POSIX_C_SOURCE 200809L
#include "widekeys.h"
#include "../timer.h"

static uint64_t widekeys(uint64_t x, uint64_t y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) h = widekeys_sample(h, i, x, y);
    return h;
}

void bench_widekeys(void) {
    uint64_t start;
    start = now_ns();
    measure("u64-15-bins-2", 128, start, widekeys(15, 2), 0x64c2ad40df716701);
    start = now_ns();
    measure("u64-15-bins-7", 128, start, widekeys(15, 7), 0xab7c2573e11d2634);
    start = now_ns();
    measure("u64-15-bins-64", 128, start, widekeys(15, 64), 0xdaf5a332c24e7ec9);
    start = now_ns();
    measure("u64-15-bins-256", 128, start, widekeys(15, 256), 0x4ec0f77f26e54a2e);
    start = now_ns();
    measure("u64-16-bins-2", 128, start, widekeys(16, 2), 0xfb838391a8d25c01);
    start = now_ns();
    measure("u64-16-bins-7", 128, start, widekeys(16, 7), 0x07a1302fa9c5a9c5);
    start = now_ns();
    measure("u64-16-bins-64", 128, start, widekeys(16, 64), 0xc7747df733a40401);
    start = now_ns();
    measure("u64-16-bins-256", 128, start, widekeys(16, 256), 0x36f6d89115e18d51);
    start = now_ns();
    measure("u64-17-bins-2", 128, start, widekeys(17, 2), 0x642bfb7858674901);
    start = now_ns();
    measure("u64-17-bins-7", 128, start, widekeys(17, 7), 0x3ab86c1eb6646eca);
    start = now_ns();
    measure("u64-17-bins-64", 128, start, widekeys(17, 64), 0x3d6c4cf0dd3bc725);
    start = now_ns();
    measure("u64-17-bins-256", 128, start, widekeys(17, 256), 0xbbdff9a0b65ea5ed);
    start = now_ns();
    measure("u64-257-bins-2", 128, start, widekeys(257, 2), 0x46cdd082fd94f501);
    start = now_ns();
    measure("u64-257-bins-7", 128, start, widekeys(257, 7), 0x67b5194560b18923);
    start = now_ns();
    measure("u64-257-bins-64", 128, start, widekeys(257, 64), 0x1f59a01c60181039);
    start = now_ns();
    measure("u64-257-bins-256", 128, start, widekeys(257, 256), 0x6549e291f4eb54f9);
}
