#define _POSIX_C_SOURCE 200809L
#include "dropwave.h"
#include "../timer.h"

static uint64_t dropwave(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = dropwave_sample(h, i, n, reach);
    return h;
}

void bench_dropwave(void) {
    uint64_t start;
    start = now_ns();
    measure("dropwave-8-reach-4", 64, start, dropwave(8, 4), 0xd9e838f7abb454c1);
    start = now_ns();
    measure("dropwave-8-reach-5", 64, start, dropwave(8, 5), 0x89ea731e3039ca33);
    start = now_ns();
    measure("dropwave-8-reach-6", 64, start, dropwave(8, 6), 0xe47608876bd6b6a3);
    start = now_ns();
    measure("dropwave-8-reach-8", 64, start, dropwave(8, 8), 0xb771959368832e78);
    start = now_ns();
    measure("dropwave-13-reach-4", 64, start, dropwave(13, 4), 0xe45677ffeb51c561);
    start = now_ns();
    measure("dropwave-13-reach-5", 64, start, dropwave(13, 5), 0xdbce02b6e8a22e8e);
    start = now_ns();
    measure("dropwave-13-reach-6", 64, start, dropwave(13, 6), 0xeee588e644046979);
    start = now_ns();
    measure("dropwave-13-reach-8", 64, start, dropwave(13, 8), 0x128ef72c730f5abc);
    start = now_ns();
    measure("dropwave-21-reach-4", 64, start, dropwave(21, 4), 0xdd75f548d9f7dca3);
    start = now_ns();
    measure("dropwave-21-reach-5", 64, start, dropwave(21, 5), 0xd834d4a239836b5a);
    start = now_ns();
    measure("dropwave-21-reach-6", 64, start, dropwave(21, 6), 0x862d9048b8c2dd98);
    start = now_ns();
    measure("dropwave-21-reach-8", 64, start, dropwave(21, 8), 0xb269ac90ddc677b5);
    start = now_ns();
    measure("dropwave-32-reach-4", 64, start, dropwave(32, 4), 0xde0cf984725fdc08);
    start = now_ns();
    measure("dropwave-32-reach-5", 64, start, dropwave(32, 5), 0x6a1f3135a5a2ad10);
    start = now_ns();
    measure("dropwave-32-reach-6", 64, start, dropwave(32, 6), 0x11d3fffd762ad843);
    start = now_ns();
    measure("dropwave-32-reach-8", 64, start, dropwave(32, 8), 0xc2df6ab2cd918894);
}
