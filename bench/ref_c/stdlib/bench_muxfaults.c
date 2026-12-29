#define _POSIX_C_SOURCE 200809L
#include "muxfaults.h"
#include "../timer.h"

static uint64_t muxfaults(uint64_t x, uint64_t y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) h = muxfaults_sample(h, i, x, y);
    return h;
}

void bench_muxfaults(void) {
    uint64_t start;
    start = now_ns();
    measure("mux-1-recv-1", 128, start, muxfaults(1, 1), 0xfd717112b166e3a0);
    start = now_ns();
    measure("mux-1-recv-33", 128, start, muxfaults(1, 33), 0x2cef9b49f62cc980);
    start = now_ns();
    measure("mux-1-recv-64", 128, start, muxfaults(1, 64), 0xc263430c1febddc2);
    start = now_ns();
    measure("mux-1-recv-65", 128, start, muxfaults(1, 65), 0xb6a1ab1fc5a2e7ae);
    start = now_ns();
    measure("mux-2-recv-1", 128, start, muxfaults(2, 1), 0xc6eaa48bcba316aa);
    start = now_ns();
    measure("mux-2-recv-33", 128, start, muxfaults(2, 33), 0xa1a4c59e022ffb8a);
    start = now_ns();
    measure("mux-2-recv-64", 128, start, muxfaults(2, 64), 0x5d6d7f5f744de41c);
    start = now_ns();
    measure("mux-2-recv-65", 128, start, muxfaults(2, 65), 0xe23e64131edacad4);
    start = now_ns();
    measure("mux-31-recv-1", 128, start, muxfaults(31, 1), 0x687a19ec46ac1f5c);
    start = now_ns();
    measure("mux-31-recv-33", 128, start, muxfaults(31, 33), 0x60cabbe85b8bb29c);
    start = now_ns();
    measure("mux-31-recv-64", 128, start, muxfaults(31, 64), 0xdb6e30f12a36715a);
    start = now_ns();
    measure("mux-31-recv-65", 128, start, muxfaults(31, 65), 0x31a130357f47e5f6);
    start = now_ns();
    measure("mux-64-recv-1", 128, start, muxfaults(64, 1), 0xb0d5ee18f44597c0);
    start = now_ns();
    measure("mux-64-recv-33", 128, start, muxfaults(64, 33), 0xb2c59c130b5bddc0);
    start = now_ns();
    measure("mux-64-recv-64", 128, start, muxfaults(64, 64), 0x51dea94aacb26d30);
    start = now_ns();
    measure("mux-64-recv-65", 128, start, muxfaults(64, 65), 0x6c4c8c8c5ac94f40);
}
