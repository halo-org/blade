#define _POSIX_C_SOURCE 200809L
#include "sortcuts.h"
#include "../timer.h"

static uint64_t sortcuts(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = sortcuts_sample(h, i, n, reach);
    return h;
}

void bench_sortcuts(void) {
    uint64_t start;
    start = now_ns();
    measure("sortcuts-8-reach-4", 64, start, sortcuts(8, 4), 0x0a469199e81b1bcb);
    start = now_ns();
    measure("sortcuts-8-reach-5", 64, start, sortcuts(8, 5), 0xea3b12e6aed3faf9);
    start = now_ns();
    measure("sortcuts-8-reach-6", 64, start, sortcuts(8, 6), 0x848caa5ea3419e17);
    start = now_ns();
    measure("sortcuts-8-reach-8", 64, start, sortcuts(8, 8), 0xbfb3e88f94821081);
    start = now_ns();
    measure("sortcuts-13-reach-4", 64, start, sortcuts(13, 4), 0x55d1e218611d4c63);
    start = now_ns();
    measure("sortcuts-13-reach-5", 64, start, sortcuts(13, 5), 0x2746886e808b50b1);
    start = now_ns();
    measure("sortcuts-13-reach-6", 64, start, sortcuts(13, 6), 0xa2ece20985f4c1c1);
    start = now_ns();
    measure("sortcuts-13-reach-8", 64, start, sortcuts(13, 8), 0x328a9bf886b50f73);
    start = now_ns();
    measure("sortcuts-21-reach-4", 64, start, sortcuts(21, 4), 0xfe3bc8f6c0802499);
    start = now_ns();
    measure("sortcuts-21-reach-5", 64, start, sortcuts(21, 5), 0xe6ea5120ecbc741d);
    start = now_ns();
    measure("sortcuts-21-reach-6", 64, start, sortcuts(21, 6), 0xe21c969074264699);
    start = now_ns();
    measure("sortcuts-21-reach-8", 64, start, sortcuts(21, 8), 0xa11e9c833c5a36b5);
    start = now_ns();
    measure("sortcuts-32-reach-4", 64, start, sortcuts(32, 4), 0x16e60a2cecdab08d);
    start = now_ns();
    measure("sortcuts-32-reach-5", 64, start, sortcuts(32, 5), 0x0de3715a28099149);
    start = now_ns();
    measure("sortcuts-32-reach-6", 64, start, sortcuts(32, 6), 0x22b919fff6c9a271);
    start = now_ns();
    measure("sortcuts-32-reach-8", 64, start, sortcuts(32, 8), 0x8f5187b961579ab7);
}
