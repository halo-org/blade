#define _POSIX_C_SOURCE 200809L
#include "wildhits.h"
#include "../timer.h"

static uint64_t wildhits(unsigned n, unsigned width) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = wildhits_sample(h, i, n, width);
    return h;
}

void bench_wildhits(void) {
    uint64_t start;
    start = now_ns();
    measure("wildhits-12-width-1", 64, start, wildhits(12, 1), 0x126201543d9305e1);
    start = now_ns();
    measure("wildhits-12-width-3", 64, start, wildhits(12, 3), 0x47e3378bc42c224f);
    start = now_ns();
    measure("wildhits-12-width-6", 64, start, wildhits(12, 6), 0xab8a8ac9e4ffbfe3);
    start = now_ns();
    measure("wildhits-12-width-9", 64, start, wildhits(12, 9), 0x9f38d7fbfc72c974);
    start = now_ns();
    measure("wildhits-24-width-1", 64, start, wildhits(24, 1), 0xea6c1394c41436fc);
    start = now_ns();
    measure("wildhits-24-width-3", 64, start, wildhits(24, 3), 0xd2a9319b1ac2b951);
    start = now_ns();
    measure("wildhits-24-width-6", 64, start, wildhits(24, 6), 0xe46af0346b436155);
    start = now_ns();
    measure("wildhits-24-width-9", 64, start, wildhits(24, 9), 0x21e33b48e1ec2b2a);
    start = now_ns();
    measure("wildhits-41-width-1", 64, start, wildhits(41, 1), 0x692060b4f6bbc7d5);
    start = now_ns();
    measure("wildhits-41-width-3", 64, start, wildhits(41, 3), 0x513b78efce8563a1);
    start = now_ns();
    measure("wildhits-41-width-6", 64, start, wildhits(41, 6), 0x0cfd376f05db376c);
    start = now_ns();
    measure("wildhits-41-width-9", 64, start, wildhits(41, 9), 0x2d10e7c67b2a8796);
    start = now_ns();
    measure("wildhits-64-width-1", 64, start, wildhits(64, 1), 0xfd1635e79eb50624);
    start = now_ns();
    measure("wildhits-64-width-3", 64, start, wildhits(64, 3), 0x14c1739db8a7d6d7);
    start = now_ns();
    measure("wildhits-64-width-6", 64, start, wildhits(64, 6), 0xa08ee796eae35c1e);
    start = now_ns();
    measure("wildhits-64-width-9", 64, start, wildhits(64, 9), 0xadceb03faa9b5427);
}
