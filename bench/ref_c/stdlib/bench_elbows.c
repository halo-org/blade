#define _POSIX_C_SOURCE 200809L
#include "elbows.h"
#include "../timer.h"

static uint64_t elbows(unsigned n, unsigned density) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = elbows_sample(h, i, n, density);
    return h;
}

void bench_elbows(void) {
    uint64_t start;
    start = now_ns();
    measure("elbows-3-density-1", 64, start, elbows(3, 1), 0xda8a0f6b8cbef4a0);
    start = now_ns();
    measure("elbows-3-density-4", 64, start, elbows(3, 4), 0x31809adaa1fcd60a);
    start = now_ns();
    measure("elbows-3-density-8", 64, start, elbows(3, 8), 0x1ee69c3c3cb8e845);
    start = now_ns();
    measure("elbows-3-density-13", 64, start, elbows(3, 13), 0xd2bb75d0c34f1c41);
    start = now_ns();
    measure("elbows-5-density-1", 64, start, elbows(5, 1), 0xc498bc7027cc24d6);
    start = now_ns();
    measure("elbows-5-density-4", 64, start, elbows(5, 4), 0xc2112b4209f3635b);
    start = now_ns();
    measure("elbows-5-density-8", 64, start, elbows(5, 8), 0x448d20d67ffbe0eb);
    start = now_ns();
    measure("elbows-5-density-13", 64, start, elbows(5, 13), 0x8266208b996b5241);
    start = now_ns();
    measure("elbows-7-density-1", 64, start, elbows(7, 1), 0xd261872e69948303);
    start = now_ns();
    measure("elbows-7-density-4", 64, start, elbows(7, 4), 0x82b59daec3076711);
    start = now_ns();
    measure("elbows-7-density-8", 64, start, elbows(7, 8), 0x0edd98bd923eb41b);
    start = now_ns();
    measure("elbows-7-density-13", 64, start, elbows(7, 13), 0x908db2d007fdb1c1);
    start = now_ns();
    measure("elbows-9-density-1", 64, start, elbows(9, 1), 0x0abdb3b36dd9412e);
    start = now_ns();
    measure("elbows-9-density-4", 64, start, elbows(9, 4), 0xf8afa8da8bcb571e);
    start = now_ns();
    measure("elbows-9-density-8", 64, start, elbows(9, 8), 0xbff0511f80e9e9d8);
    start = now_ns();
    measure("elbows-9-density-13", 64, start, elbows(9, 13), 0x6a7f35e4aa5872c1);
}
