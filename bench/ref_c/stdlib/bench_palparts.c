#define _POSIX_C_SOURCE 200809L
#include "palparts.h"
#include "../timer.h"

static uint64_t palparts(unsigned n, unsigned kinds) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = palparts_sample(h, i, n, kinds);
    return h;
}

void bench_palparts(void) {
    uint64_t start;
    start = now_ns();
    measure("palparts-6-kinds-2", 64, start, palparts(6, 2), 0x1d3b77f4593f916f);
    start = now_ns();
    measure("palparts-6-kinds-3", 64, start, palparts(6, 3), 0x5438c24a47f5a1d8);
    start = now_ns();
    measure("palparts-6-kinds-5", 64, start, palparts(6, 5), 0x0168e4dd1d6a2d25);
    start = now_ns();
    measure("palparts-6-kinds-11", 64, start, palparts(6, 11), 0x17ebc3110b9cfd90);
    start = now_ns();
    measure("palparts-13-kinds-2", 64, start, palparts(13, 2), 0x9bfc201d52cc2859);
    start = now_ns();
    measure("palparts-13-kinds-3", 64, start, palparts(13, 3), 0xc8c52317196efca8);
    start = now_ns();
    measure("palparts-13-kinds-5", 64, start, palparts(13, 5), 0x6350516d1b4e5d2c);
    start = now_ns();
    measure("palparts-13-kinds-11", 64, start, palparts(13, 11), 0x5810d6a749adf40d);
    start = now_ns();
    measure("palparts-24-kinds-2", 64, start, palparts(24, 2), 0x23aac4fc4acde722);
    start = now_ns();
    measure("palparts-24-kinds-3", 64, start, palparts(24, 3), 0xf045e60f4c43d1c5);
    start = now_ns();
    measure("palparts-24-kinds-5", 64, start, palparts(24, 5), 0xd1b7a3d6234414dc);
    start = now_ns();
    measure("palparts-24-kinds-11", 64, start, palparts(24, 11), 0x66e4273f39b28206);
    start = now_ns();
    measure("palparts-40-kinds-2", 64, start, palparts(40, 2), 0x018572872d8f2f94);
    start = now_ns();
    measure("palparts-40-kinds-3", 64, start, palparts(40, 3), 0x8ec055f66eb7cf58);
    start = now_ns();
    measure("palparts-40-kinds-5", 64, start, palparts(40, 5), 0xf822309c2a2c24cd);
    start = now_ns();
    measure("palparts-40-kinds-11", 64, start, palparts(40, 11), 0x7213f4b712bcb58d);
}
