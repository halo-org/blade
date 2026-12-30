#define _POSIX_C_SOURCE 200809L
#include "endpicks.h"
#include "../timer.h"

static uint64_t endpicks(unsigned n, unsigned values) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = endpicks_sample(h, i, n, values);
    return h;
}

void bench_endpicks(void) {
    uint64_t start;
    start = now_ns();
    measure("endpicks-4-values-1", 64, start, endpicks(4, 1), 0x6bcb815d5a019301);
    start = now_ns();
    measure("endpicks-4-values-3", 64, start, endpicks(4, 3), 0xa090e9f96b4463a0);
    start = now_ns();
    measure("endpicks-4-values-9", 64, start, endpicks(4, 9), 0x7de821ef0794b9f1);
    start = now_ns();
    measure("endpicks-4-values-32", 64, start, endpicks(4, 32), 0x5042320d0f66b992);
    start = now_ns();
    measure("endpicks-8-values-1", 64, start, endpicks(8, 1), 0x62541d5997c26701);
    start = now_ns();
    measure("endpicks-8-values-3", 64, start, endpicks(8, 3), 0xe2313e1ca7a61614);
    start = now_ns();
    measure("endpicks-8-values-9", 64, start, endpicks(8, 9), 0xaf21745911666f86);
    start = now_ns();
    measure("endpicks-8-values-32", 64, start, endpicks(8, 32), 0x6793407e1946277b);
    start = now_ns();
    measure("endpicks-11-values-1", 64, start, endpicks(11, 1), 0x505f0a0a74188c81);
    start = now_ns();
    measure("endpicks-11-values-3", 64, start, endpicks(11, 3), 0x845f39238d3a3649);
    start = now_ns();
    measure("endpicks-11-values-9", 64, start, endpicks(11, 9), 0x5ff4c7df65b49b14);
    start = now_ns();
    measure("endpicks-11-values-32", 64, start, endpicks(11, 32), 0x9b1f31f86a1d90d5);
    start = now_ns();
    measure("endpicks-15-values-1", 64, start, endpicks(15, 1), 0x5c36999021ecd401);
    start = now_ns();
    measure("endpicks-15-values-3", 64, start, endpicks(15, 3), 0x1e458d5ce0ee963d);
    start = now_ns();
    measure("endpicks-15-values-9", 64, start, endpicks(15, 9), 0xaaf55e75bd52f67c);
    start = now_ns();
    measure("endpicks-15-values-32", 64, start, endpicks(15, 32), 0x0692bf99e5b0bf09);
}
