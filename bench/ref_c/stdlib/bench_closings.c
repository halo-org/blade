#define _POSIX_C_SOURCE 200809L
#include "closings.h"
#include "../timer.h"

static uint64_t closings(uint64_t x, uint64_t y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 256; ++i) h = closings_sample(h, i, x, y);
    return h;
}

void bench_closings(void) {
    uint64_t start;
    start = now_ns();
    measure("close-998-plain", 256, start, closings(998, 0), 0x18d597b34755acf9);
    start = now_ns();
    measure("close-998-masked", 256, start, closings(998, 1), 0x397a89be917b7c61);
    start = now_ns();
    measure("close-998-badtext", 256, start, closings(998, 2), 0xe4c0b544fca2d701);
    start = now_ns();
    measure("close-998-badtext-masked", 256, start, closings(998, 3), 0x59f6d928d9a466e1);
    start = now_ns();
    measure("close-1008-plain", 256, start, closings(1008, 0), 0x8732b14570885c49);
    start = now_ns();
    measure("close-1008-masked", 256, start, closings(1008, 1), 0xcb537ecd8c07bfc1);
    start = now_ns();
    measure("close-1008-badtext", 256, start, closings(1008, 2), 0x283082849d6824a1);
    start = now_ns();
    measure("close-1008-badtext-masked", 256, start, closings(1008, 3), 0x24110b4ecbd4c4f1);
    start = now_ns();
    measure("close-2998-plain", 256, start, closings(2998, 0), 0x7877dbfc69cd1f11);
    start = now_ns();
    measure("close-2998-masked", 256, start, closings(2998, 1), 0x5648c6180fdbf91);
    start = now_ns();
    measure("close-2998-badtext", 256, start, closings(2998, 2), 0x572181cce1200be1);
    start = now_ns();
    measure("close-2998-badtext-masked", 256, start, closings(2998, 3), 0x1c2ac14d44003511);
    start = now_ns();
    measure("close-4998-plain", 256, start, closings(4998, 0), 0x45e0b67cb660ad99);
    start = now_ns();
    measure("close-4998-masked", 256, start, closings(4998, 1), 0xbb3145867a36ff51);
    start = now_ns();
    measure("close-4998-badtext", 256, start, closings(4998, 2), 0xdb8742996cc55061);
    start = now_ns();
    measure("close-4998-badtext-masked", 256, start, closings(4998, 3), 0x7b2aaa8e0cf3df71);
}
