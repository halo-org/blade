#define _POSIX_C_SOURCE 200809L
#include "medians.h"
#include "../timer.h"

static uint64_t medians(unsigned width, unsigned kinds) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = medians_sample(h, i, width, kinds);
    return h;
}

void bench_medians(void) {
    uint64_t start;
    start = now_ns();
    measure("median-2-range-2", 64, start, medians(2, 2), 0xd1448f7148c60cfe);
    start = now_ns();
    measure("median-2-range-7", 64, start, medians(2, 7), 0xc09146920aa2715c);
    start = now_ns();
    measure("median-2-range-31", 64, start, medians(2, 31), 0x26b0cc3010edd4b3);
    start = now_ns();
    measure("median-2-range-127", 64, start, medians(2, 127), 0x40fa493d3a8925fe);
    start = now_ns();
    measure("median-15-range-2", 64, start, medians(15, 2), 0x97abb17aaba6d201);
    start = now_ns();
    measure("median-15-range-7", 64, start, medians(15, 7), 0x2924e01f2145eb04);
    start = now_ns();
    measure("median-15-range-31", 64, start, medians(15, 31), 0x3cec7854e3cc955e);
    start = now_ns();
    measure("median-15-range-127", 64, start, medians(15, 127), 0x28a9a55ad9c94381);
    start = now_ns();
    measure("median-16-range-2", 64, start, medians(16, 2), 0x2d41a56e29f80192);
    start = now_ns();
    measure("median-16-range-7", 64, start, medians(16, 7), 0xa04b381b188b6338);
    start = now_ns();
    measure("median-16-range-31", 64, start, medians(16, 31), 0xe7b3ebb0c752b4bd);
    start = now_ns();
    measure("median-16-range-127", 64, start, medians(16, 127), 0xab2f3255033a2fa7);
    start = now_ns();
    measure("median-33-range-2", 64, start, medians(33, 2), 0xa3a3c65cd7407a10);
    start = now_ns();
    measure("median-33-range-7", 64, start, medians(33, 7), 0xe7ce99929f508cb0);
    start = now_ns();
    measure("median-33-range-31", 64, start, medians(33, 31), 0xae86758e03d3344b);
    start = now_ns();
    measure("median-33-range-127", 64, start, medians(33, 127), 0x9c809e9eefd1b9c0);
}
