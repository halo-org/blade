#define _POSIX_C_SOURCE 200809L
#include "movefront.h"
#include "../timer.h"

static uint64_t movefront(unsigned n, unsigned kinds) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = movefront_sample(h, i, n, kinds);
    return h;
}

void bench_movefront(void) {
    uint64_t start;
    start = now_ns();
    measure("movefront-16-kinds-3", 64, start, movefront(16, 3), 0x8fc3bdc93a7b5b91);
    start = now_ns();
    measure("movefront-16-kinds-8", 64, start, movefront(16, 8), 0x5d9eb74bf3ebe1c6);
    start = now_ns();
    measure("movefront-16-kinds-31", 64, start, movefront(16, 31), 0x60a4fc11a07a319e);
    start = now_ns();
    measure("movefront-16-kinds-64", 64, start, movefront(16, 64), 0x9282cb41f3b0c929);
    start = now_ns();
    measure("movefront-49-kinds-3", 64, start, movefront(49, 3), 0x31d95bd90b3173b4);
    start = now_ns();
    measure("movefront-49-kinds-8", 64, start, movefront(49, 8), 0x9d0afadc52d2cf4d);
    start = now_ns();
    measure("movefront-49-kinds-31", 64, start, movefront(49, 31), 0xbeb36c0f9277aec9);
    start = now_ns();
    measure("movefront-49-kinds-64", 64, start, movefront(49, 64), 0xe06eec962d36718c);
    start = now_ns();
    measure("movefront-96-kinds-3", 64, start, movefront(96, 3), 0x22ae91957145dcdf);
    start = now_ns();
    measure("movefront-96-kinds-8", 64, start, movefront(96, 8), 0xfb5cf5cdecfe0cca);
    start = now_ns();
    measure("movefront-96-kinds-31", 64, start, movefront(96, 31), 0xd35e3ea4dfa92fd0);
    start = now_ns();
    measure("movefront-96-kinds-64", 64, start, movefront(96, 64), 0x1c35514906fbc955);
    start = now_ns();
    measure("movefront-127-kinds-3", 64, start, movefront(127, 3), 0xbd6e35ea02b649d9);
    start = now_ns();
    measure("movefront-127-kinds-8", 64, start, movefront(127, 8), 0x130543348fe2413e);
    start = now_ns();
    measure("movefront-127-kinds-31", 64, start, movefront(127, 31), 0x9c5e614c6a5b567f);
    start = now_ns();
    measure("movefront-127-kinds-64", 64, start, movefront(127, 64), 0xe3f82ff9763e97cf);
}
