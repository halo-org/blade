#define _POSIX_C_SOURCE 200809L
#include "pulsecycles.h"
#include "../timer.h"

static uint64_t pulsecycles(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsecycles_sample(h, i, n, level);
    return h;
}

void bench_pulsecycles(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsecycles-7-level-2", 64, start, pulsecycles(7, 2), 0xe5fb07c0de1b8cd8);
    start = now_ns();
    measure("pulsecycles-7-level-5", 64, start, pulsecycles(7, 5), 0x832f810cbfd35882);
    start = now_ns();
    measure("pulsecycles-7-level-9", 64, start, pulsecycles(7, 9), 0x5ef0eff722b0bb5a);
    start = now_ns();
    measure("pulsecycles-7-level-14", 64, start, pulsecycles(7, 14), 0x8ceab9d8ab5c6f95);
    start = now_ns();
    measure("pulsecycles-13-level-2", 64, start, pulsecycles(13, 2), 0xd8c32814828573f5);
    start = now_ns();
    measure("pulsecycles-13-level-5", 64, start, pulsecycles(13, 5), 0xdc5b7d80b0baf65c);
    start = now_ns();
    measure("pulsecycles-13-level-9", 64, start, pulsecycles(13, 9), 0x9d04f0258e8d7752);
    start = now_ns();
    measure("pulsecycles-13-level-14", 64, start, pulsecycles(13, 14), 0x28a226ca7bf7c12a);
    start = now_ns();
    measure("pulsecycles-20-level-2", 64, start, pulsecycles(20, 2), 0x2a4f941f98d852e0);
    start = now_ns();
    measure("pulsecycles-20-level-5", 64, start, pulsecycles(20, 5), 0x1918d34da3237364);
    start = now_ns();
    measure("pulsecycles-20-level-9", 64, start, pulsecycles(20, 9), 0x3d65723dbc892713);
    start = now_ns();
    measure("pulsecycles-20-level-14", 64, start, pulsecycles(20, 14), 0xcf3575d96ce0611d);
    start = now_ns();
    measure("pulsecycles-32-level-2", 64, start, pulsecycles(32, 2), 0xdb7c44aa51de6376);
    start = now_ns();
    measure("pulsecycles-32-level-5", 64, start, pulsecycles(32, 5), 0xc6a88f4078154734);
    start = now_ns();
    measure("pulsecycles-32-level-9", 64, start, pulsecycles(32, 9), 0x999f92b5f147a8ec);
    start = now_ns();
    measure("pulsecycles-32-level-14", 64, start, pulsecycles(32, 14), 0xd1cb890cdabd985f);
}
