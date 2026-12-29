#define _POSIX_C_SOURCE 200809L
#include "slidemoves.h"
#include "../timer.h"

static uint64_t slidemoves(unsigned n, unsigned gap) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 16; ++i)
        h = slidemoves_sample(h, i, n, gap);
    return h;
}

void bench_slidemoves(void) {
    uint64_t start;
    start = now_ns();
    measure("slide-128-gap-1", 16, start, slidemoves(128, 1), 0x92739b22ddce6461);
    start = now_ns();
    measure("slide-128-gap-3", 16, start, slidemoves(128, 3), 0xc3d4fba53d0895f1);
    start = now_ns();
    measure("slide-128-gap-16", 16, start, slidemoves(128, 16), 0x25dcdf8d98825421);
    start = now_ns();
    measure("slide-128-gap-127", 16, start, slidemoves(128, 127), 0xbaacc0e970ab2881);
    start = now_ns();
    measure("slide-4095-gap-1", 16, start, slidemoves(4095, 1), 0xec91758e79a2a0f1);
    start = now_ns();
    measure("slide-4095-gap-3", 16, start, slidemoves(4095, 3), 0x1bfa3a9e7a0dd561);
    start = now_ns();
    measure("slide-4095-gap-16", 16, start, slidemoves(4095, 16), 0xc6874d1f09fc48f1);
    start = now_ns();
    measure("slide-4095-gap-127", 16, start, slidemoves(4095, 127), 0xf191b6dcdb307e71);
    start = now_ns();
    measure("slide-4096-gap-1", 16, start, slidemoves(4096, 1), 0x9e06382b10803ae1);
    start = now_ns();
    measure("slide-4096-gap-3", 16, start, slidemoves(4096, 3), 0x58c5a809680fc7d1);
    start = now_ns();
    measure("slide-4096-gap-16", 16, start, slidemoves(4096, 16), 0xaacbb2a59b4f04a1);
    start = now_ns();
    measure("slide-4096-gap-127", 16, start, slidemoves(4096, 127), 0x1dc75d91984dcf01);
    start = now_ns();
    measure("slide-4097-gap-1", 16, start, slidemoves(4097, 1), 0xd54192b84e4c6411);
    start = now_ns();
    measure("slide-4097-gap-3", 16, start, slidemoves(4097, 3), 0x1f202f83da1a00c1);
    start = now_ns();
    measure("slide-4097-gap-16", 16, start, slidemoves(4097, 16), 0x940e0113f81057e1);
    start = now_ns();
    measure("slide-4097-gap-127", 16, start, slidemoves(4097, 127), 0xce1a64a11e6eb641);
}
