#define _POSIX_C_SOURCE 200809L
#include "fuelstarts.h"
#include "../timer.h"

static uint64_t fuelstarts(unsigned n, unsigned cost) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = fuelstarts_sample(h, i, n, cost);
    return h;
}

void bench_fuelstarts(void) {
    uint64_t start;
    start = now_ns();
    measure("fuelstarts-5-cost-2", 64, start, fuelstarts(5, 2), 0x4321325207d54c9a);
    start = now_ns();
    measure("fuelstarts-5-cost-6", 64, start, fuelstarts(5, 6), 0x71e7427abfda30fb);
    start = now_ns();
    measure("fuelstarts-5-cost-8", 64, start, fuelstarts(5, 8), 0x49d7cca28eed3463);
    start = now_ns();
    measure("fuelstarts-5-cost-12", 64, start, fuelstarts(5, 12), 0x43f8657b2686afcf);
    start = now_ns();
    measure("fuelstarts-13-cost-2", 64, start, fuelstarts(13, 2), 0x7b7f4aac0c6f3f72);
    start = now_ns();
    measure("fuelstarts-13-cost-6", 64, start, fuelstarts(13, 6), 0x19cf67c79dbbfd);
    start = now_ns();
    measure("fuelstarts-13-cost-8", 64, start, fuelstarts(13, 8), 0x811ea02fa4d9d9d1);
    start = now_ns();
    measure("fuelstarts-13-cost-12", 64, start, fuelstarts(13, 12), 0xb70e01c51d033d98);
    start = now_ns();
    measure("fuelstarts-31-cost-2", 64, start, fuelstarts(31, 2), 0x8d550302d198a200);
    start = now_ns();
    measure("fuelstarts-31-cost-6", 64, start, fuelstarts(31, 6), 0x4fb9fb2a1f3bd3d1);
    start = now_ns();
    measure("fuelstarts-31-cost-8", 64, start, fuelstarts(31, 8), 0x16de354297d3e03b);
    start = now_ns();
    measure("fuelstarts-31-cost-12", 64, start, fuelstarts(31, 12), 0x4e93fc596830aea8);
    start = now_ns();
    measure("fuelstarts-64-cost-2", 64, start, fuelstarts(64, 2), 0xc833919928554ec9);
    start = now_ns();
    measure("fuelstarts-64-cost-6", 64, start, fuelstarts(64, 6), 0x2b360b68dcef596b);
    start = now_ns();
    measure("fuelstarts-64-cost-8", 64, start, fuelstarts(64, 8), 0xd2caaea5fd40dbc9);
    start = now_ns();
    measure("fuelstarts-64-cost-12", 64, start, fuelstarts(64, 12), 0xbd9066036c2e3c95);
}
