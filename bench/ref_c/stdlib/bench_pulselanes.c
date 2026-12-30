#define _POSIX_C_SOURCE 200809L
#include "pulselanes.h"
#include "../timer.h"

static uint64_t pulselanes(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulselanes_sample(h, i, n, level);
    return h;
}

void bench_pulselanes(void) {
    uint64_t start;
    start = now_ns();
    measure("pulselanes-7-level-2", 64, start, pulselanes(7, 2), 0x6dd3e26059f21d74);
    start = now_ns();
    measure("pulselanes-7-level-5", 64, start, pulselanes(7, 5), 0xee6348cbc4fa7b30);
    start = now_ns();
    measure("pulselanes-7-level-9", 64, start, pulselanes(7, 9), 0xb3f1c84dde6632dc);
    start = now_ns();
    measure("pulselanes-7-level-14", 64, start, pulselanes(7, 14), 0x41abbd26fb9ef470);
    start = now_ns();
    measure("pulselanes-13-level-2", 64, start, pulselanes(13, 2), 0x143b34dd630082cf);
    start = now_ns();
    measure("pulselanes-13-level-5", 64, start, pulselanes(13, 5), 0xe10636f9469c6b4f);
    start = now_ns();
    measure("pulselanes-13-level-9", 64, start, pulselanes(13, 9), 0x34cb84f81b0a582a);
    start = now_ns();
    measure("pulselanes-13-level-14", 64, start, pulselanes(13, 14), 0xc93ce685875506c5);
    start = now_ns();
    measure("pulselanes-20-level-2", 64, start, pulselanes(20, 2), 0x9c02fb9a85040dd9);
    start = now_ns();
    measure("pulselanes-20-level-5", 64, start, pulselanes(20, 5), 0x86a90e5e2d8b51ef);
    start = now_ns();
    measure("pulselanes-20-level-9", 64, start, pulselanes(20, 9), 0xa30458235d261cd9);
    start = now_ns();
    measure("pulselanes-20-level-14", 64, start, pulselanes(20, 14), 0x4bf2d796e7858cba);
    start = now_ns();
    measure("pulselanes-32-level-2", 64, start, pulselanes(32, 2), 0x21b514dd852b106e);
    start = now_ns();
    measure("pulselanes-32-level-5", 64, start, pulselanes(32, 5), 0x25568d1b929e6c88);
    start = now_ns();
    measure("pulselanes-32-level-9", 64, start, pulselanes(32, 9), 0xb41abd883f2ac8d3);
    start = now_ns();
    measure("pulselanes-32-level-14", 64, start, pulselanes(32, 14), 0x02ff2acd68ce7d76);
}
