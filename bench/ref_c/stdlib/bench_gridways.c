#define _POSIX_C_SOURCE 200809L
#include "gridways.h"
#include "../timer.h"

static uint64_t gridways(unsigned n, unsigned density) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = gridways_sample(h, i, n, density);
    return h;
}

void bench_gridways(void) {
    uint64_t start;
    start = now_ns();
    measure("gridways-3-density-1", 64, start, gridways(3, 1), 0xcdffea7dd0d87233);
    start = now_ns();
    measure("gridways-3-density-2", 64, start, gridways(3, 2), 0x8e523f3336f693b2);
    start = now_ns();
    measure("gridways-3-density-4", 64, start, gridways(3, 4), 0x2bd4a2985716ced6);
    start = now_ns();
    measure("gridways-3-density-8", 64, start, gridways(3, 8), 0xb4ad16e855e269);
    start = now_ns();
    measure("gridways-5-density-1", 64, start, gridways(5, 1), 0x1c3d0a69e9eaecc6);
    start = now_ns();
    measure("gridways-5-density-2", 64, start, gridways(5, 2), 0x77b6e6545d858a2d);
    start = now_ns();
    measure("gridways-5-density-4", 64, start, gridways(5, 4), 0xd59e967e84b0d844);
    start = now_ns();
    measure("gridways-5-density-8", 64, start, gridways(5, 8), 0xa8bd13bfa8b6a395);
    start = now_ns();
    measure("gridways-7-density-1", 64, start, gridways(7, 1), 0x2e1762ec27bce398);
    start = now_ns();
    measure("gridways-7-density-2", 64, start, gridways(7, 2), 0x3c81b543be662878);
    start = now_ns();
    measure("gridways-7-density-4", 64, start, gridways(7, 4), 0x5a174010d78e00b1);
    start = now_ns();
    measure("gridways-7-density-8", 64, start, gridways(7, 8), 0xed8ec16b2ba73eb7);
    start = now_ns();
    measure("gridways-8-density-1", 64, start, gridways(8, 1), 0xda32c42f905984e9);
    start = now_ns();
    measure("gridways-8-density-2", 64, start, gridways(8, 2), 0x7d42bf5b4f31490b);
    start = now_ns();
    measure("gridways-8-density-4", 64, start, gridways(8, 4), 0xe668be856a0dc88d);
    start = now_ns();
    measure("gridways-8-density-8", 64, start, gridways(8, 8), 0x7e94b5299f23ecba);
}
