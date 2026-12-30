#define _POSIX_C_SOURCE 200809L
#include "nextkeys.h"
#include "../timer.h"

static uint64_t nextkeys(unsigned n, unsigned kinds) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = nextkeys_sample(h, i, n, kinds);
    return h;
}

void bench_nextkeys(void) {
    uint64_t start;
    start = now_ns();
    measure("nextkeys-4-kinds-2", 64, start, nextkeys(4, 2), 0xb98a43e35f2e290e);
    start = now_ns();
    measure("nextkeys-4-kinds-3", 64, start, nextkeys(4, 3), 0xd87c95498b4eec97);
    start = now_ns();
    measure("nextkeys-4-kinds-8", 64, start, nextkeys(4, 8), 0x9a20e0fe522feaa4);
    start = now_ns();
    measure("nextkeys-4-kinds-32", 64, start, nextkeys(4, 32), 0x64d9481f140721ca);
    start = now_ns();
    measure("nextkeys-9-kinds-2", 64, start, nextkeys(9, 2), 0xc1da28326dbfe7a6);
    start = now_ns();
    measure("nextkeys-9-kinds-3", 64, start, nextkeys(9, 3), 0xeca8d356ef63fe25);
    start = now_ns();
    measure("nextkeys-9-kinds-8", 64, start, nextkeys(9, 8), 0x9ad4f3f09507e920);
    start = now_ns();
    measure("nextkeys-9-kinds-32", 64, start, nextkeys(9, 32), 0xb732e33d970891fa);
    start = now_ns();
    measure("nextkeys-17-kinds-2", 64, start, nextkeys(17, 2), 0x57860db68c5c9ca5);
    start = now_ns();
    measure("nextkeys-17-kinds-3", 64, start, nextkeys(17, 3), 0x23bed1521d6e722a);
    start = now_ns();
    measure("nextkeys-17-kinds-8", 64, start, nextkeys(17, 8), 0x51f7623193eff4b3);
    start = now_ns();
    measure("nextkeys-17-kinds-32", 64, start, nextkeys(17, 32), 0xbd7cde733227b01);
    start = now_ns();
    measure("nextkeys-32-kinds-2", 64, start, nextkeys(32, 2), 0x62716cb1a48c7422);
    start = now_ns();
    measure("nextkeys-32-kinds-3", 64, start, nextkeys(32, 3), 0x1c5f0929c9e03487);
    start = now_ns();
    measure("nextkeys-32-kinds-8", 64, start, nextkeys(32, 8), 0x1af506be125cc382);
    start = now_ns();
    measure("nextkeys-32-kinds-32", 64, start, nextkeys(32, 32), 0xdea52e604a9007c0);
}
