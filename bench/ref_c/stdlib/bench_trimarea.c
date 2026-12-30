#define _POSIX_C_SOURCE 200809L
#include "trimarea.h"
#include "../timer.h"

static uint64_t trimarea(unsigned n, unsigned side) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = trimarea_sample(h, i, n, side);
    return h;
}

void bench_trimarea(void) {
    uint64_t start;
    start = now_ns();
    measure("trimarea-4-side-2", 64, start, trimarea(4, 2), 0x9dc057dbd2674df5);
    start = now_ns();
    measure("trimarea-4-side-3", 64, start, trimarea(4, 3), 0x72331a3657e2700c);
    start = now_ns();
    measure("trimarea-4-side-5", 64, start, trimarea(4, 5), 0xc91fb6d207558367);
    start = now_ns();
    measure("trimarea-4-side-11", 64, start, trimarea(4, 11), 0xebfec5739ca49e06);
    start = now_ns();
    measure("trimarea-10-side-2", 64, start, trimarea(10, 2), 0x5416d1e54580ee4a);
    start = now_ns();
    measure("trimarea-10-side-3", 64, start, trimarea(10, 3), 0xf289dac36fa8b3cf);
    start = now_ns();
    measure("trimarea-10-side-5", 64, start, trimarea(10, 5), 0x9c973354c58644c3);
    start = now_ns();
    measure("trimarea-10-side-11", 64, start, trimarea(10, 11), 0xdac89d4e68256f71);
    start = now_ns();
    measure("trimarea-18-side-2", 64, start, trimarea(18, 2), 0x8cc5ae771413588d);
    start = now_ns();
    measure("trimarea-18-side-3", 64, start, trimarea(18, 3), 0x41de4988864d77f2);
    start = now_ns();
    measure("trimarea-18-side-5", 64, start, trimarea(18, 5), 0x8b0eefd099411f6e);
    start = now_ns();
    measure("trimarea-18-side-11", 64, start, trimarea(18, 11), 0x26ad796389fd3aab);
    start = now_ns();
    measure("trimarea-28-side-2", 64, start, trimarea(28, 2), 0x10e7d6d920fc3cf7);
    start = now_ns();
    measure("trimarea-28-side-3", 64, start, trimarea(28, 3), 0x448934496f2b8d6c);
    start = now_ns();
    measure("trimarea-28-side-5", 64, start, trimarea(28, 5), 0xb0b76a00a5912428);
    start = now_ns();
    measure("trimarea-28-side-11", 64, start, trimarea(28, 11), 0x22a4c560a98f99c2);
}
