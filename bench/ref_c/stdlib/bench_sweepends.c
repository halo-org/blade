#define _POSIX_C_SOURCE 200809L
#include "sweepends.h"
#include "../timer.h"

static uint64_t sweepends(unsigned n, unsigned span) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = sweepends_sample(h, i, n, span);
    return h;
}

void bench_sweepends(void) {
    uint64_t start;
    start = now_ns();
    measure("peak-3-span-1", 64, start, sweepends(3, 1), 0xc6bdab03cf50153a);
    start = now_ns();
    measure("peak-3-span-4", 64, start, sweepends(3, 4), 0x5ba5dc2a544bdc9a);
    start = now_ns();
    measure("peak-3-span-17", 64, start, sweepends(3, 17), 0xd6d3d638f33274de);
    start = now_ns();
    measure("peak-3-span-64", 64, start, sweepends(3, 64), 0xe80c5a25e87ab940);
    start = now_ns();
    measure("peak-8-span-1", 64, start, sweepends(8, 1), 0xaad34ea3f4d3cd1e);
    start = now_ns();
    measure("peak-8-span-4", 64, start, sweepends(8, 4), 0x3cd6a5789ddc8daf);
    start = now_ns();
    measure("peak-8-span-17", 64, start, sweepends(8, 17), 0xec09319bb1dadcc7);
    start = now_ns();
    measure("peak-8-span-64", 64, start, sweepends(8, 64), 0x43af40c5f430ad26);
    start = now_ns();
    measure("peak-31-span-1", 64, start, sweepends(31, 1), 0x6bae3252d23d7530);
    start = now_ns();
    measure("peak-31-span-4", 64, start, sweepends(31, 4), 0x84410d50c094eada);
    start = now_ns();
    measure("peak-31-span-17", 64, start, sweepends(31, 17), 0xbcb916fa70e78f8e);
    start = now_ns();
    measure("peak-31-span-64", 64, start, sweepends(31, 64), 0xb36fe9889bec6465);
    start = now_ns();
    measure("peak-63-span-1", 64, start, sweepends(63, 1), 0x24cabba0c6cb5212);
    start = now_ns();
    measure("peak-63-span-4", 64, start, sweepends(63, 4), 0x8693bcc2eae98fb2);
    start = now_ns();
    measure("peak-63-span-17", 64, start, sweepends(63, 17), 0x86732ebde6aad93e);
    start = now_ns();
    measure("peak-63-span-64", 64, start, sweepends(63, 64), 0x89994f81b6cbdc64);
}
