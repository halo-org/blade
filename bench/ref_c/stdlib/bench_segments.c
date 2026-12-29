#define _POSIX_C_SOURCE 200809L
#include "segments.h"
#include "../timer.h"

static uint64_t segments(unsigned x, unsigned y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 256; ++i) h = walk_segments(h, i, x, y);
    return h;
}

void bench_segments(void) {
    uint64_t start;
    start = now_ns();
    measure("dots-1-root", 256, start, segments(1, 0), 0xef1b6f5195a15f83);
    start = now_ns();
    measure("dots-1-relative", 256, start, segments(1, 1), 0xac1b26a866142b1b);
    start = now_ns();
    measure("dots-1-empty", 256, start, segments(1, 2), 0x481f3a1f1ae4f7db);
    start = now_ns();
    measure("dots-1-escaped", 256, start, segments(1, 3), 0x7aff09aa317f8afe);
    start = now_ns();
    measure("dots-2-root", 256, start, segments(2, 0), 0x3c574ae45b498977);
    start = now_ns();
    measure("dots-2-relative", 256, start, segments(2, 1), 0x7050f17cf144e69b);
    start = now_ns();
    measure("dots-2-empty", 256, start, segments(2, 2), 0x2cb2b9d74871477d);
    start = now_ns();
    measure("dots-2-escaped", 256, start, segments(2, 3), 0x71745376c14114c);
    start = now_ns();
    measure("dots-3-root", 256, start, segments(3, 0), 0x8f95009b7d517417);
    start = now_ns();
    measure("dots-3-relative", 256, start, segments(3, 1), 0x620eb58778557143);
    start = now_ns();
    measure("dots-3-empty", 256, start, segments(3, 2), 0xd3142bfd0117325);
    start = now_ns();
    measure("dots-3-escaped", 256, start, segments(3, 3), 0x7200b2861ddc1d1e);
    start = now_ns();
    measure("dots-5-root", 256, start, segments(5, 0), 0xc34ec272ae397e55);
    start = now_ns();
    measure("dots-5-relative", 256, start, segments(5, 1), 0x92992019d3dff17d);
    start = now_ns();
    measure("dots-5-empty", 256, start, segments(5, 2), 0x23d8d74ccc153a73);
    start = now_ns();
    measure("dots-5-escaped", 256, start, segments(5, 3), 0xa86e136a6562d658);
}
