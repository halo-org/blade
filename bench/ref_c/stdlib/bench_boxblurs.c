#define _POSIX_C_SOURCE 200809L
#include "boxblurs.h"
#include "../timer.h"

static uint64_t boxblurs(unsigned n, unsigned radius) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = boxblurs_sample(h, i, n, radius);
    return h;
}

void bench_boxblurs(void) {
    uint64_t start;
    start = now_ns();
    measure("boxblurs-5-radius-1", 64, start, boxblurs(5, 1), 0xb424b0344422cb1b);
    start = now_ns();
    measure("boxblurs-5-radius-2", 64, start, boxblurs(5, 2), 0x1a0bb3cb634a7e6b);
    start = now_ns();
    measure("boxblurs-5-radius-3", 64, start, boxblurs(5, 3), 0x385413ab3ac5d2b4);
    start = now_ns();
    measure("boxblurs-5-radius-4", 64, start, boxblurs(5, 4), 0x7110326c057b78a9);
    start = now_ns();
    measure("boxblurs-6-radius-1", 64, start, boxblurs(6, 1), 0x7390408417e154ea);
    start = now_ns();
    measure("boxblurs-6-radius-2", 64, start, boxblurs(6, 2), 0x6f6d983b061b5bf2);
    start = now_ns();
    measure("boxblurs-6-radius-3", 64, start, boxblurs(6, 3), 0x24666a465a95ee2c);
    start = now_ns();
    measure("boxblurs-6-radius-4", 64, start, boxblurs(6, 4), 0x42a4ba6b14304dd1);
    start = now_ns();
    measure("boxblurs-7-radius-1", 64, start, boxblurs(7, 1), 0x126254930f3d8828);
    start = now_ns();
    measure("boxblurs-7-radius-2", 64, start, boxblurs(7, 2), 0x027d55923a88d7df);
    start = now_ns();
    measure("boxblurs-7-radius-3", 64, start, boxblurs(7, 3), 0x6ff06ab980631716);
    start = now_ns();
    measure("boxblurs-7-radius-4", 64, start, boxblurs(7, 4), 0x73dab888f0565e78);
    start = now_ns();
    measure("boxblurs-8-radius-1", 64, start, boxblurs(8, 1), 0xd5aa2d1c0d98b072);
    start = now_ns();
    measure("boxblurs-8-radius-2", 64, start, boxblurs(8, 2), 0x87df3d07e0779c07);
    start = now_ns();
    measure("boxblurs-8-radius-3", 64, start, boxblurs(8, 3), 0xac3c7cd81d89fbcc);
    start = now_ns();
    measure("boxblurs-8-radius-4", 64, start, boxblurs(8, 4), 0x908f11fcda152db9);
}
