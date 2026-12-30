#define _POSIX_C_SOURCE 200809L
#include "pulsereverse.h"
#include "../timer.h"

static uint64_t pulsereverse(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsereverse_sample(h, i, n, level);
    return h;
}

void bench_pulsereverse(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsereverse-6-level-1", 64, start, pulsereverse(6, 1), 0xbb948a139170eb97);
    start = now_ns();
    measure("pulsereverse-6-level-4", 64, start, pulsereverse(6, 4), 0x6cceba31dca80027);
    start = now_ns();
    measure("pulsereverse-6-level-10", 64, start, pulsereverse(6, 10), 0x8f2e0ae4054c58cf);
    start = now_ns();
    measure("pulsereverse-6-level-15", 64, start, pulsereverse(6, 15), 0x1590e92efd43d2c1);
    start = now_ns();
    measure("pulsereverse-11-level-1", 64, start, pulsereverse(11, 1), 0xcedfb9dbb97fae2b);
    start = now_ns();
    measure("pulsereverse-11-level-4", 64, start, pulsereverse(11, 4), 0x7dbbbfa5568718fe);
    start = now_ns();
    measure("pulsereverse-11-level-10", 64, start, pulsereverse(11, 10), 0x9a5ebe35c71a0ae0);
    start = now_ns();
    measure("pulsereverse-11-level-15", 64, start, pulsereverse(11, 15), 0xf4113ff36a954808);
    start = now_ns();
    measure("pulsereverse-19-level-1", 64, start, pulsereverse(19, 1), 0xa5ad267bd85b7069);
    start = now_ns();
    measure("pulsereverse-19-level-4", 64, start, pulsereverse(19, 4), 0x0312c58ae07becf3);
    start = now_ns();
    measure("pulsereverse-19-level-10", 64, start, pulsereverse(19, 10), 0xdb869df1cdf03e09);
    start = now_ns();
    measure("pulsereverse-19-level-15", 64, start, pulsereverse(19, 15), 0x5ade46b8a2c0c8da);
    start = now_ns();
    measure("pulsereverse-32-level-1", 64, start, pulsereverse(32, 1), 0x4c6f96637a6768c5);
    start = now_ns();
    measure("pulsereverse-32-level-4", 64, start, pulsereverse(32, 4), 0x58cd04de10161e18);
    start = now_ns();
    measure("pulsereverse-32-level-10", 64, start, pulsereverse(32, 10), 0xe0f342d92b8e2997);
    start = now_ns();
    measure("pulsereverse-32-level-15", 64, start, pulsereverse(32, 15), 0x96b9460348d24640);
}
