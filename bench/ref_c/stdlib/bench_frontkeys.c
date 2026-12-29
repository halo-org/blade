#define _POSIX_C_SOURCE 200809L
#include "frontkeys.h"
#include "../timer.h"

static uint64_t frontkeys(unsigned width, unsigned stride) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = frontkeys_sample(h, i, width, stride);
    return h;
}

void bench_frontkeys(void) {
    uint64_t start;
    start = now_ns();
    measure("front-2-step-0", 64, start, frontkeys(2, 0), 0xd3a5c6f726792681);
    start = now_ns();
    measure("front-2-step-1", 64, start, frontkeys(2, 1), 0xec8ab95bf8244901);
    start = now_ns();
    measure("front-2-step-255", 64, start, frontkeys(2, 255), 0xc88b4cd682f1dde1);
    start = now_ns();
    measure("front-2-step-1025", 64, start, frontkeys(2, 1025), 0x955e7935f1e0e181);
    start = now_ns();
    measure("front-3-step-0", 64, start, frontkeys(3, 0), 0x2baea67d43688e41);
    start = now_ns();
    measure("front-3-step-1", 64, start, frontkeys(3, 1), 0x281fe4e58129a41);
    start = now_ns();
    measure("front-3-step-255", 64, start, frontkeys(3, 255), 0x7e7c9b5ab0e08e15);
    start = now_ns();
    measure("front-3-step-1025", 64, start, frontkeys(3, 1025), 0xa35f051c305ea741);
    start = now_ns();
    measure("front-5-step-0", 64, start, frontkeys(5, 0), 0x984bece372cc9fc1);
    start = now_ns();
    measure("front-5-step-1", 64, start, frontkeys(5, 1), 0x29d3246ad1e8af41);
    start = now_ns();
    measure("front-5-step-255", 64, start, frontkeys(5, 255), 0x7854a05513d0636d);
    start = now_ns();
    measure("front-5-step-1025", 64, start, frontkeys(5, 1025), 0xe75a0dd6228b3641);
    start = now_ns();
    measure("front-8-step-0", 64, start, frontkeys(8, 0), 0x50928ee4c5a5c881);
    start = now_ns();
    measure("front-8-step-1", 64, start, frontkeys(8, 1), 0x699a1d9eb4dc81);
    start = now_ns();
    measure("front-8-step-255", 64, start, frontkeys(8, 255), 0x6b586f423006f919);
    start = now_ns();
    measure("front-8-step-1025", 64, start, frontkeys(8, 1025), 0xd0237a1cb227981);
}
