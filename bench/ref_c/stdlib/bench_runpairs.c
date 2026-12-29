#define _POSIX_C_SOURCE 200809L
#include "runpairs.h"
#include "../timer.h"

static uint64_t runpairs(unsigned n, unsigned width) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i)
        h = runpairs_sample(h, i, n, width);
    return h;
}

void bench_runpairs(void) {
    uint64_t start;
    start = now_ns();
    measure("rle-31-width-1", 128, start, runpairs(31, 1), 0x81af033ff10fc281);
    start = now_ns();
    measure("rle-31-width-2", 128, start, runpairs(31, 2), 0x7f65167d86417c81);
    start = now_ns();
    measure("rle-31-width-7", 128, start, runpairs(31, 7), 0x4988126586ff900d);
    start = now_ns();
    measure("rle-31-width-31", 128, start, runpairs(31, 31), 0x2fadd36472a553de);
    start = now_ns();
    measure("rle-64-width-1", 128, start, runpairs(64, 1), 0xe11f977a2e680201);
    start = now_ns();
    measure("rle-64-width-2", 128, start, runpairs(64, 2), 0xcb54b14665af9801);
    start = now_ns();
    measure("rle-64-width-7", 128, start, runpairs(64, 7), 0xf958ee54d19eb62e);
    start = now_ns();
    measure("rle-64-width-31", 128, start, runpairs(64, 31), 0xb70c13a25fb4d305);
    start = now_ns();
    measure("rle-127-width-1", 128, start, runpairs(127, 1), 0xaec685fb88b3b681);
    start = now_ns();
    measure("rle-127-width-2", 128, start, runpairs(127, 2), 0x5a8e492872f97c81);
    start = now_ns();
    measure("rle-127-width-7", 128, start, runpairs(127, 7), 0xc6d63e674ef19db3);
    start = now_ns();
    measure("rle-127-width-31", 128, start, runpairs(127, 31), 0xd5eed28a03ff717d);
    start = now_ns();
    measure("rle-128-width-1", 128, start, runpairs(128, 1), 0x1c99290015083c01);
    start = now_ns();
    measure("rle-128-width-2", 128, start, runpairs(128, 2), 0x243ceb70fc38f901);
    start = now_ns();
    measure("rle-128-width-7", 128, start, runpairs(128, 7), 0x4dd761e06f4925cc);
    start = now_ns();
    measure("rle-128-width-31", 128, start, runpairs(128, 31), 0x9e6ffd40b35eab3d);
}
