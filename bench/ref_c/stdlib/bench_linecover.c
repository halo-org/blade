#define _POSIX_C_SOURCE 200809L
#include "linecover.h"
#include "../timer.h"

static uint64_t linecover(unsigned n, unsigned width) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = linecover_sample(h, i, n, width);
    return h;
}

void bench_linecover(void) {
    uint64_t start;
    start = now_ns();
    measure("linecover-9-width-1", 64, start, linecover(9, 1), 0x2cbb356ea5f33da3);
    start = now_ns();
    measure("linecover-9-width-3", 64, start, linecover(9, 3), 0xcbf63c3a06062703);
    start = now_ns();
    measure("linecover-9-width-7", 64, start, linecover(9, 7), 0xa8b88ec64a8f75c3);
    start = now_ns();
    measure("linecover-9-width-16", 64, start, linecover(9, 16), 0x942d9629da44ad96);
    start = now_ns();
    measure("linecover-24-width-1", 64, start, linecover(24, 1), 0x7fa36d8212526fb1);
    start = now_ns();
    measure("linecover-24-width-3", 64, start, linecover(24, 3), 0x9eff4f8861ba7c4b);
    start = now_ns();
    measure("linecover-24-width-7", 64, start, linecover(24, 7), 0xab9b062ccd01fe11);
    start = now_ns();
    measure("linecover-24-width-16", 64, start, linecover(24, 16), 0x5313f28e6eb06c31);
    start = now_ns();
    measure("linecover-37-width-1", 64, start, linecover(37, 1), 0x52959bd73e8d93a1);
    start = now_ns();
    measure("linecover-37-width-3", 64, start, linecover(37, 3), 0xb38ca375078ffbab);
    start = now_ns();
    measure("linecover-37-width-7", 64, start, linecover(37, 7), 0x537b0c40f2a8ff66);
    start = now_ns();
    measure("linecover-37-width-16", 64, start, linecover(37, 16), 0xc745a13b0030f1c5);
    start = now_ns();
    measure("linecover-64-width-1", 64, start, linecover(64, 1), 0x9d8a274f406d055b);
    start = now_ns();
    measure("linecover-64-width-3", 64, start, linecover(64, 3), 0x5e5a737cebdcb7a4);
    start = now_ns();
    measure("linecover-64-width-7", 64, start, linecover(64, 7), 0xd6dbbf3d7a1de61e);
    start = now_ns();
    measure("linecover-64-width-16", 64, start, linecover(64, 16), 0x87f225bf14a53686);
}
