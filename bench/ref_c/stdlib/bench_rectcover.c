#define _POSIX_C_SOURCE 200809L
#include "rectcover.h"
#include "../timer.h"

static uint64_t rectcover(unsigned n, unsigned span) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = rectcover_sample(h, i, n, span);
    return h;
}

void bench_rectcover(void) {
    uint64_t start;
    start = now_ns();
    measure("cover-5-span-1", 64, start, rectcover(5, 1), 0x2c5abe3e12458689);
    start = now_ns();
    measure("cover-5-span-3", 64, start, rectcover(5, 3), 0x10bcd0cb159483d9);
    start = now_ns();
    measure("cover-5-span-7", 64, start, rectcover(5, 7), 0x66a6ca7e31b26b41);
    start = now_ns();
    measure("cover-5-span-13", 64, start, rectcover(5, 13), 0x56c9853e0ff92d90);
    start = now_ns();
    measure("cover-11-span-1", 64, start, rectcover(11, 1), 0x64e08052c55f74a1);
    start = now_ns();
    measure("cover-11-span-3", 64, start, rectcover(11, 3), 0x04fe742f366158d9);
    start = now_ns();
    measure("cover-11-span-7", 64, start, rectcover(11, 7), 0x6c9bb57e9c4d47aa);
    start = now_ns();
    measure("cover-11-span-13", 64, start, rectcover(11, 13), 0xe18d791c777b2f70);
    start = now_ns();
    measure("cover-19-span-1", 64, start, rectcover(19, 1), 0xf4b0c738bdc69851);
    start = now_ns();
    measure("cover-19-span-3", 64, start, rectcover(19, 3), 0x8a1adce6d651964d);
    start = now_ns();
    measure("cover-19-span-7", 64, start, rectcover(19, 7), 0x187f63a94c780e6d);
    start = now_ns();
    measure("cover-19-span-13", 64, start, rectcover(19, 13), 0x66ed151094821863);
    start = now_ns();
    measure("cover-29-span-1", 64, start, rectcover(29, 1), 0x029551fc9fe80901);
    start = now_ns();
    measure("cover-29-span-3", 64, start, rectcover(29, 3), 0x6c57ee8894d2d9cf);
    start = now_ns();
    measure("cover-29-span-7", 64, start, rectcover(29, 7), 0xa87994f4142cf918);
    start = now_ns();
    measure("cover-29-span-13", 64, start, rectcover(29, 13), 0x877e4c1afd9a52fd);
}
