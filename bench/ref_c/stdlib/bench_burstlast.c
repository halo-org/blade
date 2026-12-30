#define _POSIX_C_SOURCE 200809L
#include "burstlast.h"
#include "../timer.h"

static uint64_t burstlast(unsigned n, unsigned limit) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = burstlast_sample(h, i, n, limit);
    return h;
}

void bench_burstlast(void) {
    uint64_t start;
    start = now_ns();
    measure("burstlast-2-range-1", 64, start, burstlast(2, 1), 0xe769c9065593e201);
    start = now_ns();
    measure("burstlast-2-range-2", 64, start, burstlast(2, 2), 0x75c54554a4b43079);
    start = now_ns();
    measure("burstlast-2-range-7", 64, start, burstlast(2, 7), 0x20602ed7adb824a4);
    start = now_ns();
    measure("burstlast-2-range-29", 64, start, burstlast(2, 29), 0xac1785392bd33f72);
    start = now_ns();
    measure("burstlast-4-range-1", 64, start, burstlast(4, 1), 0x4a27f07ef1c8b301);
    start = now_ns();
    measure("burstlast-4-range-2", 64, start, burstlast(4, 2), 0x4fb68a6757a7900a);
    start = now_ns();
    measure("burstlast-4-range-7", 64, start, burstlast(4, 7), 0x9d2fb436091aeecd);
    start = now_ns();
    measure("burstlast-4-range-29", 64, start, burstlast(4, 29), 0xa369be2e617de7c0);
    start = now_ns();
    measure("burstlast-6-range-1", 64, start, burstlast(6, 1), 0xc35ba03d88e5f401);
    start = now_ns();
    measure("burstlast-6-range-2", 64, start, burstlast(6, 2), 0x0d8c84df15f08e6e);
    start = now_ns();
    measure("burstlast-6-range-7", 64, start, burstlast(6, 7), 0xa92010f7d27a4db3);
    start = now_ns();
    measure("burstlast-6-range-29", 64, start, burstlast(6, 29), 0x4771695fc21bc39a);
    start = now_ns();
    measure("burstlast-9-range-1", 64, start, burstlast(9, 1), 0x6ceb6ea04e3f9dc1);
    start = now_ns();
    measure("burstlast-9-range-2", 64, start, burstlast(9, 2), 0x64f2050f2ee43b2f);
    start = now_ns();
    measure("burstlast-9-range-7", 64, start, burstlast(9, 7), 0xf9edcb8a95049713);
    start = now_ns();
    measure("burstlast-9-range-29", 64, start, burstlast(9, 29), 0x31000bc7f75d6376);
}
