#define _POSIX_C_SOURCE 200809L
#include "pulsemissing.h"
#include "../timer.h"

static uint64_t pulsemissing(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsemissing_sample(h, i, n, level);
    return h;
}

void bench_pulsemissing(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsemissing-7-level-2", 64, start, pulsemissing(7, 2), 0xbd5ff38df860187a);
    start = now_ns();
    measure("pulsemissing-7-level-5", 64, start, pulsemissing(7, 5), 0xef076fd350e2d410);
    start = now_ns();
    measure("pulsemissing-7-level-9", 64, start, pulsemissing(7, 9), 0x4f77f92d72eef6cb);
    start = now_ns();
    measure("pulsemissing-7-level-14", 64, start, pulsemissing(7, 14), 0xa6df12c34ca35fa4);
    start = now_ns();
    measure("pulsemissing-13-level-2", 64, start, pulsemissing(13, 2), 0xabd6309cb631aa4e);
    start = now_ns();
    measure("pulsemissing-13-level-5", 64, start, pulsemissing(13, 5), 0x0f1a4f645fa24cfb);
    start = now_ns();
    measure("pulsemissing-13-level-9", 64, start, pulsemissing(13, 9), 0x8db978a68444917e);
    start = now_ns();
    measure("pulsemissing-13-level-14", 64, start, pulsemissing(13, 14), 0x9f116f3e1673fb52);
    start = now_ns();
    measure("pulsemissing-20-level-2", 64, start, pulsemissing(20, 2), 0xda595f471ef63ea0);
    start = now_ns();
    measure("pulsemissing-20-level-5", 64, start, pulsemissing(20, 5), 0x4d068d027d7964d3);
    start = now_ns();
    measure("pulsemissing-20-level-9", 64, start, pulsemissing(20, 9), 0x38f1bf85e645af4c);
    start = now_ns();
    measure("pulsemissing-20-level-14", 64, start, pulsemissing(20, 14), 0xd25d67d44eb13364);
    start = now_ns();
    measure("pulsemissing-32-level-2", 64, start, pulsemissing(32, 2), 0xf6b76d67ad98e11f);
    start = now_ns();
    measure("pulsemissing-32-level-5", 64, start, pulsemissing(32, 5), 0xc3eab2df55248c17);
    start = now_ns();
    measure("pulsemissing-32-level-9", 64, start, pulsemissing(32, 9), 0xf4c59243aa3cb21a);
    start = now_ns();
    measure("pulsemissing-32-level-14", 64, start, pulsemissing(32, 14), 0x65e2eef208153194);
}
