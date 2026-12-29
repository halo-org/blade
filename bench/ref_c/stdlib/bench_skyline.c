#define _POSIX_C_SOURCE 200809L
#include "skyline.h"
#include "../timer.h"

static uint64_t skyline(unsigned n, unsigned levels) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = skyline_sample(h, i, n, levels);
    return h;
}

void bench_skyline(void) {
    uint64_t start;
    start = now_ns();
    measure("sky-7-levels-2", 64, start, skyline(7, 2), 0x54f6a39fb0520e45);
    start = now_ns();
    measure("sky-7-levels-5", 64, start, skyline(7, 5), 0xe85c328a35499a67);
    start = now_ns();
    measure("sky-7-levels-17", 64, start, skyline(7, 17), 0xee18132d4238006d);
    start = now_ns();
    measure("sky-7-levels-63", 64, start, skyline(7, 63), 0xbec211596e2d88b2);
    start = now_ns();
    measure("sky-19-levels-2", 64, start, skyline(19, 2), 0x0436b5dfaf260489);
    start = now_ns();
    measure("sky-19-levels-5", 64, start, skyline(19, 5), 0x53ad30d503552d61);
    start = now_ns();
    measure("sky-19-levels-17", 64, start, skyline(19, 17), 0x559643afc34997a5);
    start = now_ns();
    measure("sky-19-levels-63", 64, start, skyline(19, 63), 0x61b8040df5ccd427);
    start = now_ns();
    measure("sky-32-levels-2", 64, start, skyline(32, 2), 0xffbfc6ffcf508cf3);
    start = now_ns();
    measure("sky-32-levels-5", 64, start, skyline(32, 5), 0xb10cbd3e973efd01);
    start = now_ns();
    measure("sky-32-levels-17", 64, start, skyline(32, 17), 0x68483d84c1a66080);
    start = now_ns();
    measure("sky-32-levels-63", 64, start, skyline(32, 63), 0x98baaa7e386a8b20);
    start = now_ns();
    measure("sky-61-levels-2", 64, start, skyline(61, 2), 0xdc08fce21f8e3e9c);
    start = now_ns();
    measure("sky-61-levels-5", 64, start, skyline(61, 5), 0x61c1ce0ba060ddb2);
    start = now_ns();
    measure("sky-61-levels-17", 64, start, skyline(61, 17), 0xff0e9c4d2e3a5d5b);
    start = now_ns();
    measure("sky-61-levels-63", 64, start, skyline(61, 63), 0xa815b0a22e4465e8);
}
