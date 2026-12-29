#define _POSIX_C_SOURCE 200809L
#include "nestcuts.h"
#include "../timer.h"

static uint64_t nestcuts(unsigned depth, unsigned mode) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = nestcuts_sample(h, i, depth, mode);
    return h;
}

void bench_nestcuts(void) {
    uint64_t start;
    start = now_ns();
    measure("nest-1-full", 64, start, nestcuts(1, 0), 0x4a35d55a534e299);
    start = now_ns();
    measure("nest-1-brace", 64, start, nestcuts(1, 1), 0xfc504735999d8349);
    start = now_ns();
    measure("nest-1-open", 64, start, nestcuts(1, 2), 0xd14dce32f696ae29);
    start = now_ns();
    measure("nest-1-child", 64, start, nestcuts(1, 3), 0xc7d3945c4937cf11);
    start = now_ns();
    measure("nest-32-full", 64, start, nestcuts(32, 0), 0x7f85e6b6172e1ef9);
    start = now_ns();
    measure("nest-32-brace", 64, start, nestcuts(32, 1), 0xbf840c7e1a1c2a39);
    start = now_ns();
    measure("nest-32-open", 64, start, nestcuts(32, 2), 0x626d120a6b0dd2c1);
    start = now_ns();
    measure("nest-32-child", 64, start, nestcuts(32, 3), 0xa76b0e07abfd8691);
    start = now_ns();
    measure("nest-63-full", 64, start, nestcuts(63, 0), 0x98c977ccd9cc04d1);
    start = now_ns();
    measure("nest-63-brace", 64, start, nestcuts(63, 1), 0xd919e7d5210fe079);
    start = now_ns();
    measure("nest-63-open", 64, start, nestcuts(63, 2), 0x41c87acaec0f7549);
    start = now_ns();
    measure("nest-63-child", 64, start, nestcuts(63, 3), 0xafb73f35d6364c99);
    start = now_ns();
    measure("nest-64-full", 64, start, nestcuts(64, 0), 0x635d66ad311d98b9);
    start = now_ns();
    measure("nest-64-brace", 64, start, nestcuts(64, 1), 0xf6515559d9c34a39);
    start = now_ns();
    measure("nest-64-open", 64, start, nestcuts(64, 2), 0x48e29b213f3c7841);
    start = now_ns();
    measure("nest-64-child", 64, start, nestcuts(64, 3), 0x551a7048fba4be79);
}
