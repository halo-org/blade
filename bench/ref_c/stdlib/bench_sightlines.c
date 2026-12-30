#define _POSIX_C_SOURCE 200809L
#include "sightlines.h"
#include "../timer.h"

static uint64_t sightlines(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = sightlines_sample(h, i, n, reach);
    return h;
}

void bench_sightlines(void) {
    uint64_t start;
    start = now_ns();
    measure("sightlines-8-reach-4", 64, start, sightlines(8, 4), 0x81f4db7276edf8f9);
    start = now_ns();
    measure("sightlines-8-reach-5", 64, start, sightlines(8, 5), 0x1131b3221a497d10);
    start = now_ns();
    measure("sightlines-8-reach-6", 64, start, sightlines(8, 6), 0xa5be92435c670413);
    start = now_ns();
    measure("sightlines-8-reach-8", 64, start, sightlines(8, 8), 0x194c8e2e5c0d12ed);
    start = now_ns();
    measure("sightlines-13-reach-4", 64, start, sightlines(13, 4), 0x05670a63883d08e7);
    start = now_ns();
    measure("sightlines-13-reach-5", 64, start, sightlines(13, 5), 0x1ed1d69ea68214e1);
    start = now_ns();
    measure("sightlines-13-reach-6", 64, start, sightlines(13, 6), 0xa7f190a1b4a65436);
    start = now_ns();
    measure("sightlines-13-reach-8", 64, start, sightlines(13, 8), 0xb57bd5d9df155ca7);
    start = now_ns();
    measure("sightlines-21-reach-4", 64, start, sightlines(21, 4), 0xabcff7345379fb49);
    start = now_ns();
    measure("sightlines-21-reach-5", 64, start, sightlines(21, 5), 0x3c5de7b35db5d7e0);
    start = now_ns();
    measure("sightlines-21-reach-6", 64, start, sightlines(21, 6), 0x3c17bd10e92e200f);
    start = now_ns();
    measure("sightlines-21-reach-8", 64, start, sightlines(21, 8), 0x80d9348f0b2a7193);
    start = now_ns();
    measure("sightlines-32-reach-4", 64, start, sightlines(32, 4), 0x7ee55f52cb239da3);
    start = now_ns();
    measure("sightlines-32-reach-5", 64, start, sightlines(32, 5), 0x08870276c9c5b393);
    start = now_ns();
    measure("sightlines-32-reach-6", 64, start, sightlines(32, 6), 0x1a870ebd75fc05b4);
    start = now_ns();
    measure("sightlines-32-reach-8", 64, start, sightlines(32, 8), 0x71a823ffa44c1309);
}
