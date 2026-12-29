#define _POSIX_C_SOURCE 200809L
#include "activetags.h"
#include "../timer.h"

static uint64_t activetags(unsigned clients, unsigned hold) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = activetags_sample(h, i, clients, hold);
    return h;
}

void bench_activetags(void) {
    uint64_t start;
    start = now_ns();
    measure("hold-1-ticks-1", 64, start, activetags(1, 1), 0xdd761b0341b50001);
    start = now_ns();
    measure("hold-1-ticks-4", 64, start, activetags(1, 4), 0xcc7461535fff0001);
    start = now_ns();
    measure("hold-1-ticks-23", 64, start, activetags(1, 23), 0xc4c8dd56fd214b01);
    start = now_ns();
    measure("hold-1-ticks-64", 64, start, activetags(1, 64), 0x564ceef9fbc70001);
    start = now_ns();
    measure("hold-7-ticks-1", 64, start, activetags(7, 1), 0x13209ddd18c2d71a);
    start = now_ns();
    measure("hold-7-ticks-4", 64, start, activetags(7, 4), 0x3f6b83846ca13a05);
    start = now_ns();
    measure("hold-7-ticks-23", 64, start, activetags(7, 23), 0x414b0520df7b5c7b);
    start = now_ns();
    measure("hold-7-ticks-64", 64, start, activetags(7, 64), 0x3fbb95305ba1510f);
    start = now_ns();
    measure("hold-31-ticks-1", 64, start, activetags(31, 1), 0x4420f8d4f0cd8736);
    start = now_ns();
    measure("hold-31-ticks-4", 64, start, activetags(31, 4), 0x7b9079cec273252e);
    start = now_ns();
    measure("hold-31-ticks-23", 64, start, activetags(31, 23), 0xa160e45188b1a7c0);
    start = now_ns();
    measure("hold-31-ticks-64", 64, start, activetags(31, 64), 0x912c8abaf91301a4);
    start = now_ns();
    measure("hold-64-ticks-1", 64, start, activetags(64, 1), 0xb62455ba7339e987);
    start = now_ns();
    measure("hold-64-ticks-4", 64, start, activetags(64, 4), 0xe932d819efd8b2a7);
    start = now_ns();
    measure("hold-64-ticks-23", 64, start, activetags(64, 23), 0x9336e39b9b80e9ca);
    start = now_ns();
    measure("hold-64-ticks-64", 64, start, activetags(64, 64), 0x855e1cee23b711cb);
}
