#define _POSIX_C_SOURCE 200809L
#include "rowcover.h"
#include "../timer.h"

static uint64_t rowcover(unsigned n, unsigned density) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = rowcover_sample(h, i, n, density);
    return h;
}

void bench_rowcover(void) {
    uint64_t start;
    start = now_ns();
    measure("rowcover-3-density-1", 64, start, rowcover(3, 1), 0xbf4cb37ac66fe904);
    start = now_ns();
    measure("rowcover-3-density-5", 64, start, rowcover(3, 5), 0x84a87157c2f0a469);
    start = now_ns();
    measure("rowcover-3-density-11", 64, start, rowcover(3, 11), 0x366033914ecd4d74);
    start = now_ns();
    measure("rowcover-3-density-15", 64, start, rowcover(3, 15), 0x08c580118dd24727);
    start = now_ns();
    measure("rowcover-4-density-1", 64, start, rowcover(4, 1), 0xfc61ede7bdb5c305);
    start = now_ns();
    measure("rowcover-4-density-5", 64, start, rowcover(4, 5), 0x9fb67554675ad92d);
    start = now_ns();
    measure("rowcover-4-density-11", 64, start, rowcover(4, 11), 0xabb2c2cfaf84b84b);
    start = now_ns();
    measure("rowcover-4-density-15", 64, start, rowcover(4, 15), 0x495e574ac3d6de54);
    start = now_ns();
    measure("rowcover-6-density-1", 64, start, rowcover(6, 1), 0xa0fae59b9760a6d5);
    start = now_ns();
    measure("rowcover-6-density-5", 64, start, rowcover(6, 5), 0xd00af5c052151343);
    start = now_ns();
    measure("rowcover-6-density-11", 64, start, rowcover(6, 11), 0xbddc784a1511b8c6);
    start = now_ns();
    measure("rowcover-6-density-15", 64, start, rowcover(6, 15), 0x2888e3080aeb7472);
    start = now_ns();
    measure("rowcover-8-density-1", 64, start, rowcover(8, 1), 0xccb9bbd75d4380a0);
    start = now_ns();
    measure("rowcover-8-density-5", 64, start, rowcover(8, 5), 0x91667b31473e83e9);
    start = now_ns();
    measure("rowcover-8-density-11", 64, start, rowcover(8, 11), 0xcfe32a50f16cbae6);
    start = now_ns();
    measure("rowcover-8-density-15", 64, start, rowcover(8, 15), 0x3ca8d5b109786eb2);
}
