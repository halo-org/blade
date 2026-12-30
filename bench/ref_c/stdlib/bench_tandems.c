#define _POSIX_C_SOURCE 200809L
#include "tandems.h"
#include "../timer.h"

static uint64_t tandems(unsigned n, unsigned period) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = tandems_sample(h, i, n, period);
    return h;
}

void bench_tandems(void) {
    uint64_t start;
    start = now_ns();
    measure("tandems-7-period-1", 64, start, tandems(7, 1), 0x228567b5a62d3c83);
    start = now_ns();
    measure("tandems-7-period-2", 64, start, tandems(7, 2), 0xfcf4f30deae05cd3);
    start = now_ns();
    measure("tandems-7-period-4", 64, start, tandems(7, 4), 0xd0aa02ce6ee89ac7);
    start = now_ns();
    measure("tandems-7-period-7", 64, start, tandems(7, 7), 0x77e3d98815fa812e);
    start = now_ns();
    measure("tandems-14-period-1", 64, start, tandems(14, 1), 0xf4a282cc2ddacccc);
    start = now_ns();
    measure("tandems-14-period-2", 64, start, tandems(14, 2), 0xacd0944e9bcc5fa8);
    start = now_ns();
    measure("tandems-14-period-4", 64, start, tandems(14, 4), 0xbee3f86fa3f7a317);
    start = now_ns();
    measure("tandems-14-period-7", 64, start, tandems(14, 7), 0x58ead07fefe8617a);
    start = now_ns();
    measure("tandems-23-period-1", 64, start, tandems(23, 1), 0x49c43e6f02417535);
    start = now_ns();
    measure("tandems-23-period-2", 64, start, tandems(23, 2), 0x4d5f89772458edc4);
    start = now_ns();
    measure("tandems-23-period-4", 64, start, tandems(23, 4), 0x5e9c31af98ed1fb5);
    start = now_ns();
    measure("tandems-23-period-7", 64, start, tandems(23, 7), 0x1128f884382b3d89);
    start = now_ns();
    measure("tandems-40-period-1", 64, start, tandems(40, 1), 0xd0bbfa6b31f732f8);
    start = now_ns();
    measure("tandems-40-period-2", 64, start, tandems(40, 2), 0xda9203e7262cec04);
    start = now_ns();
    measure("tandems-40-period-4", 64, start, tandems(40, 4), 0x556d916f60587e0a);
    start = now_ns();
    measure("tandems-40-period-7", 64, start, tandems(40, 7), 0x4098b73d9b8e7bc0);
}
