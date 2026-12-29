#define _POSIX_C_SOURCE 200809L
#include "triads.h"
#include "../timer.h"

static uint64_t triads(unsigned n, unsigned density) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = triads_sample(h, i, n, density);
    return h;
}

void bench_triads(void) {
    uint64_t start;
    start = now_ns();
    measure("triads-7-density-1", 64, start, triads(7, 1), 0xd2ef6848779a71bb);
    start = now_ns();
    measure("triads-7-density-4", 64, start, triads(7, 4), 0x4d24bc33d79b9817);
    start = now_ns();
    measure("triads-7-density-9", 64, start, triads(7, 9), 0x670c0dbd721c0450);
    start = now_ns();
    measure("triads-7-density-16", 64, start, triads(7, 16), 0x01db78d82eae3036);
    start = now_ns();
    measure("triads-13-density-1", 64, start, triads(13, 1), 0xf344275cce5548a8);
    start = now_ns();
    measure("triads-13-density-4", 64, start, triads(13, 4), 0x2cca5ae7e02875aa);
    start = now_ns();
    measure("triads-13-density-9", 64, start, triads(13, 9), 0x39b63221c5115468);
    start = now_ns();
    measure("triads-13-density-16", 64, start, triads(13, 16), 0x94746164d0b2e980);
    start = now_ns();
    measure("triads-21-density-1", 64, start, triads(21, 1), 0x5dcea0d177a44623);
    start = now_ns();
    measure("triads-21-density-4", 64, start, triads(21, 4), 0x1e2f40b9a980af55);
    start = now_ns();
    measure("triads-21-density-9", 64, start, triads(21, 9), 0x5c5e85dd37749fbb);
    start = now_ns();
    measure("triads-21-density-16", 64, start, triads(21, 16), 0x12248e74c78c010a);
    start = now_ns();
    measure("triads-31-density-1", 64, start, triads(31, 1), 0xb85dc56e18543837);
    start = now_ns();
    measure("triads-31-density-4", 64, start, triads(31, 4), 0x9440b7d8b32c712f);
    start = now_ns();
    measure("triads-31-density-9", 64, start, triads(31, 9), 0x86c7f448c11e90e4);
    start = now_ns();
    measure("triads-31-density-16", 64, start, triads(31, 16), 0xeec8c7e0e5d847cf);
}
