#define _POSIX_C_SOURCE 200809L
#include "zigrows.h"
#include "../timer.h"

static uint64_t zigrows(unsigned n, unsigned rows) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = zigrows_sample(h, i, n, rows);
    return h;
}

void bench_zigrows(void) {
    uint64_t start;
    start = now_ns();
    measure("zigrows-19-rows-2", 64, start, zigrows(19, 2), 0xaee914394c1af5c1);
    start = now_ns();
    measure("zigrows-19-rows-3", 64, start, zigrows(19, 3), 0xb0acb75c3aaf3501);
    start = now_ns();
    measure("zigrows-19-rows-6", 64, start, zigrows(19, 6), 0x7765c8c1b0c01441);
    start = now_ns();
    measure("zigrows-19-rows-11", 64, start, zigrows(19, 11), 0x9f96c6f4863c001);
    start = now_ns();
    measure("zigrows-32-rows-2", 64, start, zigrows(32, 2), 0x936a6a8b7bd852c1);
    start = now_ns();
    measure("zigrows-32-rows-3", 64, start, zigrows(32, 3), 0x364eb33f2130b941);
    start = now_ns();
    measure("zigrows-32-rows-6", 64, start, zigrows(32, 6), 0xa89fa681abed00c1);
    start = now_ns();
    measure("zigrows-32-rows-11", 64, start, zigrows(32, 11), 0x9f5b1e3306e9c141);
    start = now_ns();
    measure("zigrows-73-rows-2", 64, start, zigrows(73, 2), 0xce3d9843fb97c8c1);
    start = now_ns();
    measure("zigrows-73-rows-3", 64, start, zigrows(73, 3), 0xa4b29e8e9ae1d841);
    start = now_ns();
    measure("zigrows-73-rows-6", 64, start, zigrows(73, 6), 0xf84048be7a18c4c1);
    start = now_ns();
    measure("zigrows-73-rows-11", 64, start, zigrows(73, 11), 0x8a50446dd91f9bc1);
    start = now_ns();
    measure("zigrows-127-rows-2", 64, start, zigrows(127, 2), 0x32511055dd53e241);
    start = now_ns();
    measure("zigrows-127-rows-3", 64, start, zigrows(127, 3), 0xc5a32f1eb22d6c41);
    start = now_ns();
    measure("zigrows-127-rows-6", 64, start, zigrows(127, 6), 0x9d0874671571f1c1);
    start = now_ns();
    measure("zigrows-127-rows-11", 64, start, zigrows(127, 11), 0xf535f70d56121601);
}
