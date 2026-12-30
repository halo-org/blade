#define _POSIX_C_SOURCE 200809L
#include "pulseweave.h"
#include "../timer.h"

static uint64_t pulseweave(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulseweave_sample(h, i, n, level);
    return h;
}

void bench_pulseweave(void) {
    uint64_t start;
    start = now_ns();
    measure("pulseweave-7-level-2", 64, start, pulseweave(7, 2), 0x2b0b124c9102630e);
    start = now_ns();
    measure("pulseweave-7-level-5", 64, start, pulseweave(7, 5), 0x5c6911a122c6646e);
    start = now_ns();
    measure("pulseweave-7-level-9", 64, start, pulseweave(7, 9), 0x12230dafceb6bf92);
    start = now_ns();
    measure("pulseweave-7-level-14", 64, start, pulseweave(7, 14), 0x811a085c6abcab6d);
    start = now_ns();
    measure("pulseweave-13-level-2", 64, start, pulseweave(13, 2), 0x773a47ec53e92b5a);
    start = now_ns();
    measure("pulseweave-13-level-5", 64, start, pulseweave(13, 5), 0x8bde919a60040bd0);
    start = now_ns();
    measure("pulseweave-13-level-9", 64, start, pulseweave(13, 9), 0x279dc2361b9a75c4);
    start = now_ns();
    measure("pulseweave-13-level-14", 64, start, pulseweave(13, 14), 0xdadb0dffcaca718a);
    start = now_ns();
    measure("pulseweave-20-level-2", 64, start, pulseweave(20, 2), 0x642f1e5fb8986957);
    start = now_ns();
    measure("pulseweave-20-level-5", 64, start, pulseweave(20, 5), 0xd347a386e77f7ebf);
    start = now_ns();
    measure("pulseweave-20-level-9", 64, start, pulseweave(20, 9), 0x183a2d8cac71ea4a);
    start = now_ns();
    measure("pulseweave-20-level-14", 64, start, pulseweave(20, 14), 0xbebe811d3387fa21);
    start = now_ns();
    measure("pulseweave-32-level-2", 64, start, pulseweave(32, 2), 0x4209216853c0441b);
    start = now_ns();
    measure("pulseweave-32-level-5", 64, start, pulseweave(32, 5), 0x5652c39dc2d4c80c);
    start = now_ns();
    measure("pulseweave-32-level-9", 64, start, pulseweave(32, 9), 0x67719eaabae3855c);
    start = now_ns();
    measure("pulseweave-32-level-14", 64, start, pulseweave(32, 14), 0x3475784943b005dc);
}
