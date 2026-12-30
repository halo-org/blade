#define _POSIX_C_SOURCE 200809L
#include "swappairs.h"
#include "../timer.h"

static uint64_t swappairs(unsigned n, unsigned levels) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = swappairs_sample(h, i, n, levels);
    return h;
}

void bench_swappairs(void) {
    uint64_t start;
    start = now_ns();
    measure("swappairs-9-levels-2", 64, start, swappairs(9, 2), 0x83af8387176e8889);
    start = now_ns();
    measure("swappairs-9-levels-7", 64, start, swappairs(9, 7), 0xab99bb65247e318d);
    start = now_ns();
    measure("swappairs-9-levels-29", 64, start, swappairs(9, 29), 0xa964646562e41866);
    start = now_ns();
    measure("swappairs-9-levels-256", 64, start, swappairs(9, 256), 0x8e222d6907bf6ed7);
    start = now_ns();
    measure("swappairs-21-levels-2", 64, start, swappairs(21, 2), 0xd402457537ee83e8);
    start = now_ns();
    measure("swappairs-21-levels-7", 64, start, swappairs(21, 7), 0x15d8c8e78825cd35);
    start = now_ns();
    measure("swappairs-21-levels-29", 64, start, swappairs(21, 29), 0x727c98b763842779);
    start = now_ns();
    measure("swappairs-21-levels-256", 64, start, swappairs(21, 256), 0x38ae2292a6cca382);
    start = now_ns();
    measure("swappairs-39-levels-2", 64, start, swappairs(39, 2), 0x3869edd13bcb2f5c);
    start = now_ns();
    measure("swappairs-39-levels-7", 64, start, swappairs(39, 7), 0x9e2a1562c5ad6c93);
    start = now_ns();
    measure("swappairs-39-levels-29", 64, start, swappairs(39, 29), 0x690db5a66cafa0b3);
    start = now_ns();
    measure("swappairs-39-levels-256", 64, start, swappairs(39, 256), 0xf1689f78e3b1113e);
    start = now_ns();
    measure("swappairs-64-levels-2", 64, start, swappairs(64, 2), 0x38ac907dc56039d7);
    start = now_ns();
    measure("swappairs-64-levels-7", 64, start, swappairs(64, 7), 0x94eaa3475eea0cb1);
    start = now_ns();
    measure("swappairs-64-levels-29", 64, start, swappairs(64, 29), 0xa3627cebd4fe4ea3);
    start = now_ns();
    measure("swappairs-64-levels-256", 64, start, swappairs(64, 256), 0xebb83fa3aa807dfd);
}
