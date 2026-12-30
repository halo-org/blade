#define _POSIX_C_SOURCE 200809L
#include "rankriffle.h"
#include "../timer.h"

static uint64_t rankriffle(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = rankriffle_sample(h, i, n, reach);
    return h;
}

void bench_rankriffle(void) {
    uint64_t start;
    start = now_ns();
    measure("rankriffle-8-reach-4", 64, start, rankriffle(8, 4), 0xd950c699719329b6);
    start = now_ns();
    measure("rankriffle-8-reach-5", 64, start, rankriffle(8, 5), 0xc8c5b099eddadfb2);
    start = now_ns();
    measure("rankriffle-8-reach-6", 64, start, rankriffle(8, 6), 0x6de1929ad2043b5f);
    start = now_ns();
    measure("rankriffle-8-reach-8", 64, start, rankriffle(8, 8), 0x90a1fdf86b06aba4);
    start = now_ns();
    measure("rankriffle-13-reach-4", 64, start, rankriffle(13, 4), 0x366691063e40fe27);
    start = now_ns();
    measure("rankriffle-13-reach-5", 64, start, rankriffle(13, 5), 0xe75e3fd478b059dc);
    start = now_ns();
    measure("rankriffle-13-reach-6", 64, start, rankriffle(13, 6), 0xad7ca93ccfaabc5b);
    start = now_ns();
    measure("rankriffle-13-reach-8", 64, start, rankriffle(13, 8), 0xb72c7b96f2a22cdb);
    start = now_ns();
    measure("rankriffle-21-reach-4", 64, start, rankriffle(21, 4), 0x5ff657b00aec3bc5);
    start = now_ns();
    measure("rankriffle-21-reach-5", 64, start, rankriffle(21, 5), 0x0566d6d6c9516f20);
    start = now_ns();
    measure("rankriffle-21-reach-6", 64, start, rankriffle(21, 6), 0x2456b1b0604b93c3);
    start = now_ns();
    measure("rankriffle-21-reach-8", 64, start, rankriffle(21, 8), 0xaa736563342b1f7b);
    start = now_ns();
    measure("rankriffle-32-reach-4", 64, start, rankriffle(32, 4), 0xcc37adf6b6160fa7);
    start = now_ns();
    measure("rankriffle-32-reach-5", 64, start, rankriffle(32, 5), 0x0775a67cf51284db);
    start = now_ns();
    measure("rankriffle-32-reach-6", 64, start, rankriffle(32, 6), 0x379c265c3426e0a6);
    start = now_ns();
    measure("rankriffle-32-reach-8", 64, start, rankriffle(32, 8), 0xc62efb5752822a01);
}
