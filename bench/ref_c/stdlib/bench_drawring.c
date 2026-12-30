#define _POSIX_C_SOURCE 200809L
#include "drawring.h"
#include "../timer.h"

static uint64_t drawring(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = drawring_sample(h, i, n, reach);
    return h;
}

void bench_drawring(void) {
    uint64_t start;
    start = now_ns();
    measure("drawring-8-reach-4", 64, start, drawring(8, 4), 0x108e40d02daf31f8);
    start = now_ns();
    measure("drawring-8-reach-5", 64, start, drawring(8, 5), 0x0eff566a2a2476fb);
    start = now_ns();
    measure("drawring-8-reach-6", 64, start, drawring(8, 6), 0xc340036d6f2c51cd);
    start = now_ns();
    measure("drawring-8-reach-8", 64, start, drawring(8, 8), 0x993d2fb5c605c936);
    start = now_ns();
    measure("drawring-13-reach-4", 64, start, drawring(13, 4), 0x5eca3a9e7a3dc3d5);
    start = now_ns();
    measure("drawring-13-reach-5", 64, start, drawring(13, 5), 0xbec58830193d1602);
    start = now_ns();
    measure("drawring-13-reach-6", 64, start, drawring(13, 6), 0xc6fd9108454f5123);
    start = now_ns();
    measure("drawring-13-reach-8", 64, start, drawring(13, 8), 0x0ff977b44f19e49b);
    start = now_ns();
    measure("drawring-21-reach-4", 64, start, drawring(21, 4), 0x340e2859fc7f0292);
    start = now_ns();
    measure("drawring-21-reach-5", 64, start, drawring(21, 5), 0x04b2fe7f8fa7f375);
    start = now_ns();
    measure("drawring-21-reach-6", 64, start, drawring(21, 6), 0xd5f661ebba5a671c);
    start = now_ns();
    measure("drawring-21-reach-8", 64, start, drawring(21, 8), 0x7a2bfcf4b19dbb50);
    start = now_ns();
    measure("drawring-32-reach-4", 64, start, drawring(32, 4), 0x53d493b3606baa4b);
    start = now_ns();
    measure("drawring-32-reach-5", 64, start, drawring(32, 5), 0xd1a2e363034cb29d);
    start = now_ns();
    measure("drawring-32-reach-6", 64, start, drawring(32, 6), 0xe0aa3c907b09eee7);
    start = now_ns();
    measure("drawring-32-reach-8", 64, start, drawring(32, 8), 0x491a8f6467680acd);
}
