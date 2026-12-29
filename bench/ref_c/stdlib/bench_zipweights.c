#define _POSIX_C_SOURCE 200809L
#include "zipweights.h"
#include "../timer.h"

static uint64_t zipweights(unsigned n, unsigned lag) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 160; ++i)
        h = zipweights_sample(h, i, n, lag);
    return h;
}

void bench_zipweights(void) {
    uint64_t start;
    start = now_ns();
    measure("zip-1-lag-1", 160, start, zipweights(1, 1), 0x106e8246df2f7821);
    start = now_ns();
    measure("zip-1-lag-2", 160, start, zipweights(1, 2), 0x653e018596f19921);
    start = now_ns();
    measure("zip-1-lag-7", 160, start, zipweights(1, 7), 0xf54c736bd549641);
    start = now_ns();
    measure("zip-1-lag-31", 160, start, zipweights(1, 31), 0xa661d531c652a441);
    start = now_ns();
    measure("zip-31-lag-1", 160, start, zipweights(31, 1), 0xab53d233d87b3d21);
    start = now_ns();
    measure("zip-31-lag-2", 160, start, zipweights(31, 2), 0x858219b54c449749);
    start = now_ns();
    measure("zip-31-lag-7", 160, start, zipweights(31, 7), 0x4b7cd4cb839a5465);
    start = now_ns();
    measure("zip-31-lag-31", 160, start, zipweights(31, 31), 0xae7a08befe1915e5);
    start = now_ns();
    measure("zip-32-lag-1", 160, start, zipweights(32, 1), 0xd1d0acce3da4795f);
    start = now_ns();
    measure("zip-32-lag-2", 160, start, zipweights(32, 2), 0x95c4454f65aa2437);
    start = now_ns();
    measure("zip-32-lag-7", 160, start, zipweights(32, 7), 0xf0b4801bfcf8736b);
    start = now_ns();
    measure("zip-32-lag-31", 160, start, zipweights(32, 31), 0xd1dc988b8263c35b);
    start = now_ns();
    measure("zip-129-lag-1", 160, start, zipweights(129, 1), 0x81a0d01bd372b194);
    start = now_ns();
    measure("zip-129-lag-2", 160, start, zipweights(129, 2), 0x3b7ce8f58ecaaadd);
    start = now_ns();
    measure("zip-129-lag-7", 160, start, zipweights(129, 7), 0x6127ac56b4f67a4d);
    start = now_ns();
    measure("zip-129-lag-31", 160, start, zipweights(129, 31), 0x6dbe74d7835615c9);
}
