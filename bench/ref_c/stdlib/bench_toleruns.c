#define _POSIX_C_SOURCE 200809L
#include "toleruns.h"
#include "../timer.h"

static uint64_t toleruns(unsigned n, unsigned flips) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = toleruns_sample(h, i, n, flips);
    return h;
}

void bench_toleruns(void) {
    uint64_t start;
    start = now_ns();
    measure("toleruns-8-flips-0", 64, start, toleruns(8, 0), 0x5e92035e33f26f7e);
    start = now_ns();
    measure("toleruns-8-flips-1", 64, start, toleruns(8, 1), 0x20da8fef6a61f36e);
    start = now_ns();
    measure("toleruns-8-flips-3", 64, start, toleruns(8, 3), 0x17aa2ecd07dc7824);
    start = now_ns();
    measure("toleruns-8-flips-6", 64, start, toleruns(8, 6), 0x8118574ea601faf8);
    start = now_ns();
    measure("toleruns-21-flips-0", 64, start, toleruns(21, 0), 0xaccdbeda0d3f706d);
    start = now_ns();
    measure("toleruns-21-flips-1", 64, start, toleruns(21, 1), 0xd0ddb08eb58cb80c);
    start = now_ns();
    measure("toleruns-21-flips-3", 64, start, toleruns(21, 3), 0xd8742bb83c8ee8dc);
    start = now_ns();
    measure("toleruns-21-flips-6", 64, start, toleruns(21, 6), 0x9ab986a28ef3f32b);
    start = now_ns();
    measure("toleruns-47-flips-0", 64, start, toleruns(47, 0), 0x129aa65f8ea1f8e6);
    start = now_ns();
    measure("toleruns-47-flips-1", 64, start, toleruns(47, 1), 0x39f727509f21045f);
    start = now_ns();
    measure("toleruns-47-flips-3", 64, start, toleruns(47, 3), 0x4e678ae5dff90f09);
    start = now_ns();
    measure("toleruns-47-flips-6", 64, start, toleruns(47, 6), 0xa973ec9646e4bc81);
    start = now_ns();
    measure("toleruns-96-flips-0", 64, start, toleruns(96, 0), 0x119d39cc82d533a1);
    start = now_ns();
    measure("toleruns-96-flips-1", 64, start, toleruns(96, 1), 0x1030f70794ff2139);
    start = now_ns();
    measure("toleruns-96-flips-3", 64, start, toleruns(96, 3), 0xec5e8aa2957b7b87);
    start = now_ns();
    measure("toleruns-96-flips-6", 64, start, toleruns(96, 6), 0xa478bd65e4c1aa86);
}
