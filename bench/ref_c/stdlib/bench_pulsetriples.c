#define _POSIX_C_SOURCE 200809L
#include "pulsetriples.h"
#include "../timer.h"

static uint64_t pulsetriples(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsetriples_sample(h, i, n, level);
    return h;
}

void bench_pulsetriples(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsetriples-7-level-2", 64, start, pulsetriples(7, 2), 0xd3308274bf7afcd4);
    start = now_ns();
    measure("pulsetriples-7-level-5", 64, start, pulsetriples(7, 5), 0x3b7d24f6198b4bfe);
    start = now_ns();
    measure("pulsetriples-7-level-9", 64, start, pulsetriples(7, 9), 0x3ce89b4fca648189);
    start = now_ns();
    measure("pulsetriples-7-level-14", 64, start, pulsetriples(7, 14), 0x6a74419020f07274);
    start = now_ns();
    measure("pulsetriples-13-level-2", 64, start, pulsetriples(13, 2), 0xf926ba8a28c41034);
    start = now_ns();
    measure("pulsetriples-13-level-5", 64, start, pulsetriples(13, 5), 0xebd1d7c7becf1cf0);
    start = now_ns();
    measure("pulsetriples-13-level-9", 64, start, pulsetriples(13, 9), 0x219a05fe4cbcf49b);
    start = now_ns();
    measure("pulsetriples-13-level-14", 64, start, pulsetriples(13, 14), 0x5496ebfe65c401a3);
    start = now_ns();
    measure("pulsetriples-20-level-2", 64, start, pulsetriples(20, 2), 0xe9e0f0e35624c1fd);
    start = now_ns();
    measure("pulsetriples-20-level-5", 64, start, pulsetriples(20, 5), 0xebfcc6034e61f3d7);
    start = now_ns();
    measure("pulsetriples-20-level-9", 64, start, pulsetriples(20, 9), 0xe3661edd3dc4d7af);
    start = now_ns();
    measure("pulsetriples-20-level-14", 64, start, pulsetriples(20, 14), 0xdaae9d8e7b38dbc5);
    start = now_ns();
    measure("pulsetriples-32-level-2", 64, start, pulsetriples(32, 2), 0x5d4db617d258859d);
    start = now_ns();
    measure("pulsetriples-32-level-5", 64, start, pulsetriples(32, 5), 0x8e744bfbd5def553);
    start = now_ns();
    measure("pulsetriples-32-level-9", 64, start, pulsetriples(32, 9), 0x6fec9ee91f8f6982);
    start = now_ns();
    measure("pulsetriples-32-level-14", 64, start, pulsetriples(32, 14), 0x5f14e13196c6476b);
}
