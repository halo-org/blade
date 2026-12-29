#define _POSIX_C_SOURCE 200809L
#include "fusedmaps.h"
#include "../timer.h"

static uint64_t fusedmaps(unsigned n, unsigned cut) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 256; ++i)
        h = fusedmaps_sample(h, i, n, cut);
    return h;
}

void bench_fusedmaps(void) {
    uint64_t start;
    start = now_ns();
    measure("fused-7-cut-1", 256, start, fusedmaps(7, 1), 0x4ce3c7c9cf4f57b0);
    start = now_ns();
    measure("fused-7-cut-16", 256, start, fusedmaps(7, 16), 0xc394d7f661845ee5);
    start = now_ns();
    measure("fused-7-cut-127", 256, start, fusedmaps(7, 127), 0x76c2f6b19e6c8179);
    start = now_ns();
    measure("fused-7-cut-256", 256, start, fusedmaps(7, 256), 0xd7f934a0c5d1ec01);
    start = now_ns();
    measure("fused-31-cut-1", 256, start, fusedmaps(31, 1), 0x7b75bfe957bcc950);
    start = now_ns();
    measure("fused-31-cut-16", 256, start, fusedmaps(31, 16), 0xba8be522665735d3);
    start = now_ns();
    measure("fused-31-cut-127", 256, start, fusedmaps(31, 127), 0x698d93c5d4dd10c3);
    start = now_ns();
    measure("fused-31-cut-256", 256, start, fusedmaps(31, 256), 0x959de8590ca8fc01);
    start = now_ns();
    measure("fused-64-cut-1", 256, start, fusedmaps(64, 1), 0x842bce3a8d6c9e79);
    start = now_ns();
    measure("fused-64-cut-16", 256, start, fusedmaps(64, 16), 0xfc8f5234b5e68ff3);
    start = now_ns();
    measure("fused-64-cut-127", 256, start, fusedmaps(64, 127), 0xa3ef61f83f6ac14d);
    start = now_ns();
    measure("fused-64-cut-256", 256, start, fusedmaps(64, 256), 0xfc154c22bce7d801);
    start = now_ns();
    measure("fused-129-cut-1", 256, start, fusedmaps(129, 1), 0xfe9ce8bacc5bff78);
    start = now_ns();
    measure("fused-129-cut-16", 256, start, fusedmaps(129, 16), 0xdabe7e1ca522ac83);
    start = now_ns();
    measure("fused-129-cut-127", 256, start, fusedmaps(129, 127), 0x3461463402922771);
    start = now_ns();
    measure("fused-129-cut-256", 256, start, fusedmaps(129, 256), 0x153fc54898cb7401);
}
