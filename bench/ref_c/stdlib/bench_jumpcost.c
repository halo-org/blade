#define _POSIX_C_SOURCE 200809L
#include "jumpcost.h"
#include "../timer.h"

static uint64_t jumpcost(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = jumpcost_sample(h, i, n, reach);
    return h;
}

void bench_jumpcost(void) {
    uint64_t start;
    start = now_ns();
    measure("jumpcost-5-reach-1", 64, start, jumpcost(5, 1), 0xce7484effb779a6b);
    start = now_ns();
    measure("jumpcost-5-reach-2", 64, start, jumpcost(5, 2), 0x19e3414a31e771eb);
    start = now_ns();
    measure("jumpcost-5-reach-3", 64, start, jumpcost(5, 3), 0xcee7b1a9bf26e3c9);
    start = now_ns();
    measure("jumpcost-5-reach-5", 64, start, jumpcost(5, 5), 0x9983773b0fc596a8);
    start = now_ns();
    measure("jumpcost-9-reach-1", 64, start, jumpcost(9, 1), 0x0d24a0678e736351);
    start = now_ns();
    measure("jumpcost-9-reach-2", 64, start, jumpcost(9, 2), 0xd69293a87447caab);
    start = now_ns();
    measure("jumpcost-9-reach-3", 64, start, jumpcost(9, 3), 0x1f9f53a62914b22c);
    start = now_ns();
    measure("jumpcost-9-reach-5", 64, start, jumpcost(9, 5), 0xd8ddca19629a7405);
    start = now_ns();
    measure("jumpcost-13-reach-1", 64, start, jumpcost(13, 1), 0xc295e3adf75a7777);
    start = now_ns();
    measure("jumpcost-13-reach-2", 64, start, jumpcost(13, 2), 0xc9684ab4ea76ec9c);
    start = now_ns();
    measure("jumpcost-13-reach-3", 64, start, jumpcost(13, 3), 0xde2eef9d4f9585e1);
    start = now_ns();
    measure("jumpcost-13-reach-5", 64, start, jumpcost(13, 5), 0x1fcfaa89c7902718);
    start = now_ns();
    measure("jumpcost-16-reach-1", 64, start, jumpcost(16, 1), 0xf4b4eb6e7393896d);
    start = now_ns();
    measure("jumpcost-16-reach-2", 64, start, jumpcost(16, 2), 0xffa9e8326884bb1f);
    start = now_ns();
    measure("jumpcost-16-reach-3", 64, start, jumpcost(16, 3), 0xa55b7b911622d5c3);
    start = now_ns();
    measure("jumpcost-16-reach-5", 64, start, jumpcost(16, 5), 0xa4280be449dffc2b);
}
