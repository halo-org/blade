#define _POSIX_C_SOURCE 200809L
#include "shoremap.h"
#include "../timer.h"

static uint64_t shoremap(unsigned n, unsigned density) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = shoremap_sample(h, i, n, density);
    return h;
}

void bench_shoremap(void) {
    uint64_t start;
    start = now_ns();
    measure("shoremap-4-density-3", 64, start, shoremap(4, 3), 0xcbf74cb2436f8a65);
    start = now_ns();
    measure("shoremap-4-density-8", 64, start, shoremap(4, 8), 0xe170bcce2f6d00d8);
    start = now_ns();
    measure("shoremap-4-density-12", 64, start, shoremap(4, 12), 0xadd6d4e47f9ea7af);
    start = now_ns();
    measure("shoremap-4-density-15", 64, start, shoremap(4, 15), 0xa65f4c79701d890b);
    start = now_ns();
    measure("shoremap-5-density-3", 64, start, shoremap(5, 3), 0xd4a2a8a130ffa74b);
    start = now_ns();
    measure("shoremap-5-density-8", 64, start, shoremap(5, 8), 0x687e7bacac5e0bda);
    start = now_ns();
    measure("shoremap-5-density-12", 64, start, shoremap(5, 12), 0x07a673432ae4565b);
    start = now_ns();
    measure("shoremap-5-density-15", 64, start, shoremap(5, 15), 0x0703d9dee8f6e082);
    start = now_ns();
    measure("shoremap-7-density-3", 64, start, shoremap(7, 3), 0x9bca400c982354e8);
    start = now_ns();
    measure("shoremap-7-density-8", 64, start, shoremap(7, 8), 0x94fae7bac8cb3876);
    start = now_ns();
    measure("shoremap-7-density-12", 64, start, shoremap(7, 12), 0x92f098ac7a778987);
    start = now_ns();
    measure("shoremap-7-density-15", 64, start, shoremap(7, 15), 0x3fbdec9e40aaf33f);
    start = now_ns();
    measure("shoremap-8-density-3", 64, start, shoremap(8, 3), 0xf91d596308121885);
    start = now_ns();
    measure("shoremap-8-density-8", 64, start, shoremap(8, 8), 0x46d26a82ac8a16c3);
    start = now_ns();
    measure("shoremap-8-density-12", 64, start, shoremap(8, 12), 0xf0de3aaa8b4bc2d9);
    start = now_ns();
    measure("shoremap-8-density-15", 64, start, shoremap(8, 15), 0x584edf3b471be4d2);
}
