#define _POSIX_C_SOURCE 200809L
#include "hopcount.h"
#include "../timer.h"

static uint64_t hopcount(unsigned n, unsigned stride) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = hopcount_sample(h, i, n, stride);
    return h;
}

void bench_hopcount(void) {
    uint64_t start;
    start = now_ns();
    measure("hopcount-9-stride-1", 64, start, hopcount(9, 1), 0xf0d841abf9e67734);
    start = now_ns();
    measure("hopcount-9-stride-2", 64, start, hopcount(9, 2), 0xddb33c3b5a4a0d79);
    start = now_ns();
    measure("hopcount-9-stride-4", 64, start, hopcount(9, 4), 0x6daede5fdbd48bec);
    start = now_ns();
    measure("hopcount-9-stride-9", 64, start, hopcount(9, 9), 0x4eed21e1f4569506);
    start = now_ns();
    measure("hopcount-23-stride-1", 64, start, hopcount(23, 1), 0x86e6b9369a7d460a);
    start = now_ns();
    measure("hopcount-23-stride-2", 64, start, hopcount(23, 2), 0xfe48ed7e601596b6);
    start = now_ns();
    measure("hopcount-23-stride-4", 64, start, hopcount(23, 4), 0x3c78ff8702b52bcc);
    start = now_ns();
    measure("hopcount-23-stride-9", 64, start, hopcount(23, 9), 0xd3d7399de5d54782);
    start = now_ns();
    measure("hopcount-37-stride-1", 64, start, hopcount(37, 1), 0x738a24fb7b4407f7);
    start = now_ns();
    measure("hopcount-37-stride-2", 64, start, hopcount(37, 2), 0x1a92f971e0ae6307);
    start = now_ns();
    measure("hopcount-37-stride-4", 64, start, hopcount(37, 4), 0x890443ded80c8ea8);
    start = now_ns();
    measure("hopcount-37-stride-9", 64, start, hopcount(37, 9), 0x18e894989e1e2bb7);
    start = now_ns();
    measure("hopcount-64-stride-1", 64, start, hopcount(64, 1), 0x4f5fe893e7904afe);
    start = now_ns();
    measure("hopcount-64-stride-2", 64, start, hopcount(64, 2), 0x1b9201935368cf41);
    start = now_ns();
    measure("hopcount-64-stride-4", 64, start, hopcount(64, 4), 0xdb2b7676ac9f3275);
    start = now_ns();
    measure("hopcount-64-stride-9", 64, start, hopcount(64, 9), 0xbe5797f04457a125);
}
