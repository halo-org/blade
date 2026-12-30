#define _POSIX_C_SOURCE 200809L
#include "pulseedits.h"
#include "../timer.h"

static uint64_t pulseedits(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulseedits_sample(h, i, n, level);
    return h;
}

void bench_pulseedits(void) {
    uint64_t start;
    start = now_ns();
    measure("pulseedits-7-level-2", 64, start, pulseedits(7, 2), 0x35b2596cd59c3931);
    start = now_ns();
    measure("pulseedits-7-level-5", 64, start, pulseedits(7, 5), 0xb0af9b60755bfd3d);
    start = now_ns();
    measure("pulseedits-7-level-9", 64, start, pulseedits(7, 9), 0x1a28319b40360551);
    start = now_ns();
    measure("pulseedits-7-level-14", 64, start, pulseedits(7, 14), 0x9d5a61b3e8299007);
    start = now_ns();
    measure("pulseedits-13-level-2", 64, start, pulseedits(13, 2), 0x5e8f9ca2de8c7759);
    start = now_ns();
    measure("pulseedits-13-level-5", 64, start, pulseedits(13, 5), 0x2993e99bd1f6b2ec);
    start = now_ns();
    measure("pulseedits-13-level-9", 64, start, pulseedits(13, 9), 0xed48bc06caaf06fd);
    start = now_ns();
    measure("pulseedits-13-level-14", 64, start, pulseedits(13, 14), 0xc6570b7c4843a20c);
    start = now_ns();
    measure("pulseedits-20-level-2", 64, start, pulseedits(20, 2), 0x58e05682dbf99619);
    start = now_ns();
    measure("pulseedits-20-level-5", 64, start, pulseedits(20, 5), 0x8c5bc04e06ef10b9);
    start = now_ns();
    measure("pulseedits-20-level-9", 64, start, pulseedits(20, 9), 0x53239a9fec11f3c1);
    start = now_ns();
    measure("pulseedits-20-level-14", 64, start, pulseedits(20, 14), 0x4902b0d4cb9f5024);
    start = now_ns();
    measure("pulseedits-32-level-2", 64, start, pulseedits(32, 2), 0xd41d6e9b11d0466d);
    start = now_ns();
    measure("pulseedits-32-level-5", 64, start, pulseedits(32, 5), 0x9fdf4bca000fe27e);
    start = now_ns();
    measure("pulseedits-32-level-9", 64, start, pulseedits(32, 9), 0xcc9c25c276dbba27);
    start = now_ns();
    measure("pulseedits-32-level-14", 64, start, pulseedits(32, 14), 0x5b3f124d09a6cf13);
}
