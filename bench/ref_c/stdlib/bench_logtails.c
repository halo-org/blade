#define _POSIX_C_SOURCE 200809L
#include "logtails.h"
#include "../timer.h"

static uint64_t logtails(unsigned width, unsigned prefix) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i)
        h = logtails_sample(h, i, width, prefix);
    return h;
}

void bench_logtails(void) {
    uint64_t start;
    start = now_ns();
    measure("log-1-used-0", 128, start, logtails(1, 0), 0x5ffdcb6ec18ea93);
    start = now_ns();
    measure("log-1-used-1", 128, start, logtails(1, 1), 0x94a4c9e029635723);
    start = now_ns();
    measure("log-1-used-9", 128, start, logtails(1, 9), 0x3cf8bf9121cc0453);
    start = now_ns();
    measure("log-1-used-31", 128, start, logtails(1, 31), 0xd45476ecc4a44703);
    start = now_ns();
    measure("log-5-used-0", 128, start, logtails(5, 0), 0x66794ced99b09c67);
    start = now_ns();
    measure("log-5-used-1", 128, start, logtails(5, 1), 0xa9e774b116671617);
    start = now_ns();
    measure("log-5-used-9", 128, start, logtails(5, 9), 0xb01a376dee0e0b77);
    start = now_ns();
    measure("log-5-used-31", 128, start, logtails(5, 31), 0x1cda0f4799c0f6b7);
    start = now_ns();
    measure("log-11-used-0", 128, start, logtails(11, 0), 0xcb99672b8bb6c0d7);
    start = now_ns();
    measure("log-11-used-1", 128, start, logtails(11, 1), 0x25f7ead6cecaeedb);
    start = now_ns();
    measure("log-11-used-9", 128, start, logtails(11, 9), 0xf9076b09dcb97a0b);
    start = now_ns();
    measure("log-11-used-31", 128, start, logtails(11, 31), 0x6a9cf831bf218ca3);
    start = now_ns();
    measure("log-12-used-0", 128, start, logtails(12, 0), 0xad2466283cad9c9b);
    start = now_ns();
    measure("log-12-used-1", 128, start, logtails(12, 1), 0xcefd10645b286e8b);
    start = now_ns();
    measure("log-12-used-9", 128, start, logtails(12, 9), 0xa8708c64958df32b);
    start = now_ns();
    measure("log-12-used-31", 128, start, logtails(12, 31), 0x2576972fcc3d56b);
}
