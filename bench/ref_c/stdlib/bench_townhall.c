#define _POSIX_C_SOURCE 200809L
#include "townhall.h"
#include "../timer.h"

static uint64_t townhall(unsigned n, unsigned span) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = townhall_sample(h, i, n, span);
    return h;
}

void bench_townhall(void) {
    uint64_t start;
    start = now_ns();
    measure("townhall-3-span-2", 64, start, townhall(3, 2), 0xe96f3b50e54575b3);
    start = now_ns();
    measure("townhall-3-span-5", 64, start, townhall(3, 5), 0xbc690685d1da4983);
    start = now_ns();
    measure("townhall-3-span-11", 64, start, townhall(3, 11), 0xba73aec6cd679dc3);
    start = now_ns();
    measure("townhall-3-span-16", 64, start, townhall(3, 16), 0x3a5c7ec8d2dc0930);
    start = now_ns();
    measure("townhall-8-span-2", 64, start, townhall(8, 2), 0xd6a21355a4bfd35b);
    start = now_ns();
    measure("townhall-8-span-5", 64, start, townhall(8, 5), 0xf9b8f5fe2791bac8);
    start = now_ns();
    measure("townhall-8-span-11", 64, start, townhall(8, 11), 0x617bd203bdb10592);
    start = now_ns();
    measure("townhall-8-span-16", 64, start, townhall(8, 16), 0x2119b63268822d4e);
    start = now_ns();
    measure("townhall-15-span-2", 64, start, townhall(15, 2), 0x3292d3bad6c78046);
    start = now_ns();
    measure("townhall-15-span-5", 64, start, townhall(15, 5), 0x0992458b061bc5c7);
    start = now_ns();
    measure("townhall-15-span-11", 64, start, townhall(15, 11), 0xe6351b6ab05da218);
    start = now_ns();
    measure("townhall-15-span-16", 64, start, townhall(15, 16), 0x1eea5f5dffd1832e);
    start = now_ns();
    measure("townhall-24-span-2", 64, start, townhall(24, 2), 0xc4eb69e6bbd00215);
    start = now_ns();
    measure("townhall-24-span-5", 64, start, townhall(24, 5), 0xf32f57c80a13d603);
    start = now_ns();
    measure("townhall-24-span-11", 64, start, townhall(24, 11), 0x439fc833e6f4c19e);
    start = now_ns();
    measure("townhall-24-span-16", 64, start, townhall(24, 16), 0x673214140fee9ddc);
}
