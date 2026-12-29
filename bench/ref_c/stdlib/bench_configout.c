#define _POSIX_C_SOURCE 200809L
#include "configout.h"
#include "../timer.h"

static uint64_t configout(unsigned n, unsigned size) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = configout_sample(h, i, n, size);
    return h;
}

void bench_configout(void) {
    uint64_t start;
    start = now_ns();
    measure("cfgout-1-text-0", 64, start, configout(1, 0), 0xe118909f429ef20b);
    start = now_ns();
    measure("cfgout-1-text-1", 64, start, configout(1, 1), 0xdd25894f511750df);
    start = now_ns();
    measure("cfgout-1-text-8", 64, start, configout(1, 8), 0x9b5b8230f662f1bd);
    start = now_ns();
    measure("cfgout-1-text-15", 64, start, configout(1, 15), 0x7abd667fe2065e41);
    start = now_ns();
    measure("cfgout-7-text-0", 64, start, configout(7, 0), 0x16c184b637d0daa3);
    start = now_ns();
    measure("cfgout-7-text-1", 64, start, configout(7, 1), 0x5c3b25ab6ee70f5b);
    start = now_ns();
    measure("cfgout-7-text-8", 64, start, configout(7, 8), 0x8a9f1bdb3a514ff5);
    start = now_ns();
    measure("cfgout-7-text-15", 64, start, configout(7, 15), 0x5bcddd328ee6f5f9);
    start = now_ns();
    measure("cfgout-31-text-0", 64, start, configout(31, 0), 0x875abe5f71cf3587);
    start = now_ns();
    measure("cfgout-31-text-1", 64, start, configout(31, 1), 0xf91b07ea2b2d0ee3);
    start = now_ns();
    measure("cfgout-31-text-8", 64, start, configout(31, 8), 0x1f1f8c54d80ba871);
    start = now_ns();
    measure("cfgout-31-text-15", 64, start, configout(31, 15), 0xd219f79efc9df751);
    start = now_ns();
    measure("cfgout-64-text-0", 64, start, configout(64, 0), 0xdef55b5d2fee2cc7);
    start = now_ns();
    measure("cfgout-64-text-1", 64, start, configout(64, 1), 0x93ebcee3ccd3f12b);
    start = now_ns();
    measure("cfgout-64-text-8", 64, start, configout(64, 8), 0x9b9e80a743baea39);
    start = now_ns();
    measure("cfgout-64-text-15", 64, start, configout(64, 15), 0x1f39294f4e69a6a9);
}
