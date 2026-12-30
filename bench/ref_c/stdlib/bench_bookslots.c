#define _POSIX_C_SOURCE 200809L
#include "bookslots.h"
#include "../timer.h"

static uint64_t bookslots(unsigned n, unsigned span) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = bookslots_sample(h, i, n, span);
    return h;
}

void bench_bookslots(void) {
    uint64_t start;
    start = now_ns();
    measure("bookslots-3-span-2", 64, start, bookslots(3, 2), 0xd3ea3af90a65eee5);
    start = now_ns();
    measure("bookslots-3-span-4", 64, start, bookslots(3, 4), 0xe70f6dd14277837b);
    start = now_ns();
    measure("bookslots-3-span-7", 64, start, bookslots(3, 7), 0xff75d3537ca9f6c0);
    start = now_ns();
    measure("bookslots-3-span-13", 64, start, bookslots(3, 13), 0xa920fc9bee60c148);
    start = now_ns();
    measure("bookslots-5-span-2", 64, start, bookslots(5, 2), 0xeb7d67b08809315a);
    start = now_ns();
    measure("bookslots-5-span-4", 64, start, bookslots(5, 4), 0x475973e184a1f999);
    start = now_ns();
    measure("bookslots-5-span-7", 64, start, bookslots(5, 7), 0xe87aeaa2cfdc1a96);
    start = now_ns();
    measure("bookslots-5-span-13", 64, start, bookslots(5, 13), 0x646cf67820568b43);
    start = now_ns();
    measure("bookslots-8-span-2", 64, start, bookslots(8, 2), 0xfab4eee8c6b5f450);
    start = now_ns();
    measure("bookslots-8-span-4", 64, start, bookslots(8, 4), 0x63fe66e2519a6025);
    start = now_ns();
    measure("bookslots-8-span-7", 64, start, bookslots(8, 7), 0x2e7e0adda3c501f1);
    start = now_ns();
    measure("bookslots-8-span-13", 64, start, bookslots(8, 13), 0x4d8c2a496f932af1);
    start = now_ns();
    measure("bookslots-11-span-2", 64, start, bookslots(11, 2), 0x847ad264ebca3458);
    start = now_ns();
    measure("bookslots-11-span-4", 64, start, bookslots(11, 4), 0x931c538e86bbfa52);
    start = now_ns();
    measure("bookslots-11-span-7", 64, start, bookslots(11, 7), 0x29a9c463888102b5);
    start = now_ns();
    measure("bookslots-11-span-13", 64, start, bookslots(11, 13), 0x03f4ccefc5de653b);
}
