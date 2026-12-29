#define _POSIX_C_SOURCE 200809L
#include "drawlimits.h"
#include "../timer.h"

static uint64_t drawlimits(unsigned bits, unsigned mode) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i)
        h = drawlimits_sample(h, i, bits, mode);
    return h;
}

void bench_drawlimits(void) {
    uint64_t start;
    start = now_ns();
    measure("draw-1-low", 128, start, drawlimits(1, 0), 0xce10ce7c6f81b38f);
    start = now_ns();
    measure("draw-1-cross", 128, start, drawlimits(1, 1), 0x6c68a6f54b54737f);
    start = now_ns();
    measure("draw-1-high", 128, start, drawlimits(1, 2), 0x1e9221939c46b9e7);
    start = now_ns();
    measure("draw-1-wide", 128, start, drawlimits(1, 3), 0xeacc49cfe065b8fc);
    start = now_ns();
    measure("draw-8-low", 128, start, drawlimits(8, 0), 0x5f20546ad5012e5c);
    start = now_ns();
    measure("draw-8-cross", 128, start, drawlimits(8, 1), 0xebe2518a24c7f9c6);
    start = now_ns();
    measure("draw-8-high", 128, start, drawlimits(8, 2), 0x9237cdde47ccc170);
    start = now_ns();
    measure("draw-8-wide", 128, start, drawlimits(8, 3), 0x8a093cef75693d9f);
    start = now_ns();
    measure("draw-32-low", 128, start, drawlimits(32, 0), 0x50f284b819ba751c);
    start = now_ns();
    measure("draw-32-cross", 128, start, drawlimits(32, 1), 0x7d264f5563258060);
    start = now_ns();
    measure("draw-32-high", 128, start, drawlimits(32, 2), 0x9d75c40536d2582c);
    start = now_ns();
    measure("draw-32-wide", 128, start, drawlimits(32, 3), 0xc58e468a3aa7686f);
    start = now_ns();
    measure("draw-63-low", 128, start, drawlimits(63, 0), 0x56eb07a53f1433f4);
    start = now_ns();
    measure("draw-63-cross", 128, start, drawlimits(63, 1), 0x20604d907c6233f4);
    start = now_ns();
    measure("draw-63-high", 128, start, drawlimits(63, 2), 0xd2e5e2a0e65f33f4);
    start = now_ns();
    measure("draw-63-wide", 128, start, drawlimits(63, 3), 0x8a4d37eed5e3557d);
}
