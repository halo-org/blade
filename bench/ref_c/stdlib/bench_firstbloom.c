#define _POSIX_C_SOURCE 200809L
#include "firstbloom.h"
#include "../timer.h"

static uint64_t firstbloom(unsigned n, unsigned width) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = firstbloom_sample(h, i, n, width);
    return h;
}

void bench_firstbloom(void) {
    uint64_t start;
    start = now_ns();
    measure("firstbloom-9-width-1", 64, start, firstbloom(9, 1), 0x37a8cccf3e51b542);
    start = now_ns();
    measure("firstbloom-9-width-2", 64, start, firstbloom(9, 2), 0xe5069a5bd24d76b2);
    start = now_ns();
    measure("firstbloom-9-width-3", 64, start, firstbloom(9, 3), 0x76e9619122cdb8ac);
    start = now_ns();
    measure("firstbloom-9-width-5", 64, start, firstbloom(9, 5), 0xd0e868122f51d3e8);
    start = now_ns();
    measure("firstbloom-16-width-1", 64, start, firstbloom(16, 1), 0x9c97b0d111e675e1);
    start = now_ns();
    measure("firstbloom-16-width-2", 64, start, firstbloom(16, 2), 0x2916caa012650890);
    start = now_ns();
    measure("firstbloom-16-width-3", 64, start, firstbloom(16, 3), 0xd53f0055dc157bc6);
    start = now_ns();
    measure("firstbloom-16-width-5", 64, start, firstbloom(16, 5), 0x8d6969566cbe49be);
    start = now_ns();
    measure("firstbloom-25-width-1", 64, start, firstbloom(25, 1), 0x5fd464979dd35875);
    start = now_ns();
    measure("firstbloom-25-width-2", 64, start, firstbloom(25, 2), 0x56f96a085b58343e);
    start = now_ns();
    measure("firstbloom-25-width-3", 64, start, firstbloom(25, 3), 0x6b84d9113094959a);
    start = now_ns();
    measure("firstbloom-25-width-5", 64, start, firstbloom(25, 5), 0xdb72dcc074b39a27);
    start = now_ns();
    measure("firstbloom-33-width-1", 64, start, firstbloom(33, 1), 0x05af420191ab1dbc);
    start = now_ns();
    measure("firstbloom-33-width-2", 64, start, firstbloom(33, 2), 0x5ff49ba59a28def4);
    start = now_ns();
    measure("firstbloom-33-width-3", 64, start, firstbloom(33, 3), 0x64d6d4fdb56e71b9);
    start = now_ns();
    measure("firstbloom-33-width-5", 64, start, firstbloom(33, 5), 0x6ce884609f8244ab);
}
