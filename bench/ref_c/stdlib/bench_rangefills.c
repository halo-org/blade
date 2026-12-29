#define _POSIX_C_SOURCE 200809L
#include "rangefills.h"
#include "../timer.h"

static uint64_t rangefills(unsigned removed, unsigned limit) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) h = rangefills_sample(h, i, removed, limit);
    return h;
}

void bench_rangefills(void) {
    uint64_t start;
    start = now_ns();
    measure("rangefill-7-cap-1", 128, start, rangefills(7, 1), 0x1339c7e2f944951b);
    start = now_ns();
    measure("rangefill-7-cap-15", 128, start, rangefills(7, 15), 0x25462e82fcafd7a5);
    start = now_ns();
    measure("rangefill-7-cap-33", 128, start, rangefills(7, 33), 0x50c23deac4036fe3);
    start = now_ns();
    measure("rangefill-7-cap-80", 128, start, rangefills(7, 80), 0x8adee04a1ca4f4a9);
    start = now_ns();
    measure("rangefill-31-cap-1", 128, start, rangefills(31, 1), 0x8f62e4019123a91b);
    start = now_ns();
    measure("rangefill-31-cap-15", 128, start, rangefills(31, 15), 0x8ce5ef76f94803ff);
    start = now_ns();
    measure("rangefill-31-cap-33", 128, start, rangefills(31, 33), 0x4ed78d0d395d8d85);
    start = now_ns();
    measure("rangefill-31-cap-80", 128, start, rangefills(31, 80), 0x6e0c64580ec32057);
    start = now_ns();
    measure("rangefill-96-cap-1", 128, start, rangefills(96, 1), 0x181cc0d331a45147);
    start = now_ns();
    measure("rangefill-96-cap-15", 128, start, rangefills(96, 15), 0x6ce492c67da13123);
    start = now_ns();
    measure("rangefill-96-cap-33", 128, start, rangefills(96, 33), 0xcf63fd07a2904ffb);
    start = now_ns();
    measure("rangefill-96-cap-80", 128, start, rangefills(96, 80), 0xa568d12936e3b93b);
    start = now_ns();
    measure("rangefill-128-cap-1", 128, start, rangefills(128, 1), 0x4b272e5b78494e41);
    start = now_ns();
    measure("rangefill-128-cap-15", 128, start, rangefills(128, 15), 0x649a0aeacd3b4741);
    start = now_ns();
    measure("rangefill-128-cap-33", 128, start, rangefills(128, 33), 0xb68861a24e517cc1);
    start = now_ns();
    measure("rangefill-128-cap-80", 128, start, rangefills(128, 80), 0x4e5806aca12b1381);
}
