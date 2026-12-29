#define _POSIX_C_SOURCE 200809L
#include "beacons.h"
#include "../timer.h"

static uint64_t beacons(unsigned side, unsigned sources) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = beacons_sample(h, i, side, sources);
    return h;
}

void bench_beacons(void) {
    uint64_t start;
    start = now_ns();
    measure("grid-3-beacons-1", 64, start, beacons(3, 1), 0xe5ba7366aadadf6a);
    start = now_ns();
    measure("grid-3-beacons-2", 64, start, beacons(3, 2), 0x293ad84624b92cd5);
    start = now_ns();
    measure("grid-3-beacons-5", 64, start, beacons(3, 5), 0xbc3137f25a4b5956);
    start = now_ns();
    measure("grid-3-beacons-8", 64, start, beacons(3, 8), 0x31051b8cea3fda67);
    start = now_ns();
    measure("grid-5-beacons-1", 64, start, beacons(5, 1), 0x470168b129a801);
    start = now_ns();
    measure("grid-5-beacons-2", 64, start, beacons(5, 2), 0xcf074269ff85fc9);
    start = now_ns();
    measure("grid-5-beacons-5", 64, start, beacons(5, 5), 0xec2937c74612d566);
    start = now_ns();
    measure("grid-5-beacons-8", 64, start, beacons(5, 8), 0xaa4cd09cb224e2f5);
    start = now_ns();
    measure("grid-7-beacons-1", 64, start, beacons(7, 1), 0x2eca507bf5c496c8);
    start = now_ns();
    measure("grid-7-beacons-2", 64, start, beacons(7, 2), 0xfded9ef0f05ef6e);
    start = now_ns();
    measure("grid-7-beacons-5", 64, start, beacons(7, 5), 0xcbeb1707a919d0df);
    start = now_ns();
    measure("grid-7-beacons-8", 64, start, beacons(7, 8), 0xa56b5127f0634d50);
    start = now_ns();
    measure("grid-8-beacons-1", 64, start, beacons(8, 1), 0xf93746e4fce53b61);
    start = now_ns();
    measure("grid-8-beacons-2", 64, start, beacons(8, 2), 0x7c9fe88bfbaf89ea);
    start = now_ns();
    measure("grid-8-beacons-5", 64, start, beacons(8, 5), 0x1c8405abc3224ba5);
    start = now_ns();
    measure("grid-8-beacons-8", 64, start, beacons(8, 8), 0xcf56ebc0e8a51ba);
}
