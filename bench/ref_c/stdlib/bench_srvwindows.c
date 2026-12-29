#define _POSIX_C_SOURCE 200809L
#include "srvwindows.h"
#include "../timer.h"

static uint64_t srvwindows(unsigned owner, unsigned target) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i)
        h = srvwindows_sample(h, i, owner, target);
    return h;
}

void bench_srvwindows(void) {
    uint64_t start;
    start = now_ns();
    measure("srv-1-to-1", 128, start, srvwindows(1, 1), 0xbddbbfcab39c7bc1);
    start = now_ns();
    measure("srv-1-to-8", 128, start, srvwindows(1, 8), 0xfb326fb9a220b42d);
    start = now_ns();
    measure("srv-1-to-32", 128, start, srvwindows(1, 32), 0x3940153a89fcaff3);
    start = now_ns();
    measure("srv-1-to-63", 128, start, srvwindows(1, 63), 0x71f2840366e89e05);
    start = now_ns();
    measure("srv-7-to-1", 128, start, srvwindows(7, 1), 0xafd2ea2fc9545ba9);
    start = now_ns();
    measure("srv-7-to-8", 128, start, srvwindows(7, 8), 0x6d47531111acc111);
    start = now_ns();
    measure("srv-7-to-32", 128, start, srvwindows(7, 32), 0xbd0873deafae7c1f);
    start = now_ns();
    measure("srv-7-to-63", 128, start, srvwindows(7, 63), 0x755958402dc5bee1);
    start = now_ns();
    measure("srv-31-to-1", 128, start, srvwindows(31, 1), 0x6b9bedd895a26213);
    start = now_ns();
    measure("srv-31-to-8", 128, start, srvwindows(31, 8), 0xdd4635bcf54b786b);
    start = now_ns();
    measure("srv-31-to-32", 128, start, srvwindows(31, 32), 0x5f52f367fe3e005d);
    start = now_ns();
    measure("srv-31-to-63", 128, start, srvwindows(31, 63), 0x7316eb69a0291733);
    start = now_ns();
    measure("srv-63-to-1", 128, start, srvwindows(63, 1), 0x70d9f4c3d5514381);
    start = now_ns();
    measure("srv-63-to-8", 128, start, srvwindows(63, 8), 0x339c8c0c84c73ad1);
    start = now_ns();
    measure("srv-63-to-32", 128, start, srvwindows(63, 32), 0xf2d181e172e5d537);
    start = now_ns();
    measure("srv-63-to-63", 128, start, srvwindows(63, 63), 0x32d48b3f1811d069);
}
