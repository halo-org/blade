#define _POSIX_C_SOURCE 200809L
#include "leafcode.h"
#include "../timer.h"

static uint64_t leafcode(unsigned n, unsigned span) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = leafcode_sample(h, i, n, span);
    return h;
}

void bench_leafcode(void) {
    uint64_t start;
    start = now_ns();
    measure("leafcode-6-span-1", 64, start, leafcode(6, 1), 0x66e80ae2d952bfdb);
    start = now_ns();
    measure("leafcode-6-span-2", 64, start, leafcode(6, 2), 0x07aaeba7b9c6fcbf);
    start = now_ns();
    measure("leafcode-6-span-4", 64, start, leafcode(6, 4), 0x2af106f5ba54a01d);
    start = now_ns();
    measure("leafcode-6-span-31", 64, start, leafcode(6, 31), 0x09103077ca2be071);
    start = now_ns();
    measure("leafcode-9-span-1", 64, start, leafcode(9, 1), 0x8ff05842676b508a);
    start = now_ns();
    measure("leafcode-9-span-2", 64, start, leafcode(9, 2), 0xe3ca960286e8bf12);
    start = now_ns();
    measure("leafcode-9-span-4", 64, start, leafcode(9, 4), 0x83aec0fcf5f9baf9);
    start = now_ns();
    measure("leafcode-9-span-31", 64, start, leafcode(9, 31), 0x0a9a36f884f52879);
    start = now_ns();
    measure("leafcode-16-span-1", 64, start, leafcode(16, 1), 0x30acc32fc7104201);
    start = now_ns();
    measure("leafcode-16-span-2", 64, start, leafcode(16, 2), 0x859eb4c5cce4fdea);
    start = now_ns();
    measure("leafcode-16-span-4", 64, start, leafcode(16, 4), 0x6be7430645917b9b);
    start = now_ns();
    measure("leafcode-16-span-31", 64, start, leafcode(16, 31), 0x26fc58639d33030d);
    start = now_ns();
    measure("leafcode-31-span-1", 64, start, leafcode(31, 1), 0x65a42d9e3d17180f);
    start = now_ns();
    measure("leafcode-31-span-2", 64, start, leafcode(31, 2), 0xcab9c1406333d8f3);
    start = now_ns();
    measure("leafcode-31-span-4", 64, start, leafcode(31, 4), 0x377e0cc88b3fb2e1);
    start = now_ns();
    measure("leafcode-31-span-31", 64, start, leafcode(31, 31), 0xb9fd17db1b1aebac);
}
