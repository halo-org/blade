#define _POSIX_C_SOURCE 200809L
#include "changebags.h"
#include "../timer.h"

static uint64_t changebags(unsigned n, unsigned coins) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = changebags_sample(h, i, n, coins);
    return h;
}

void bench_changebags(void) {
    uint64_t start;
    start = now_ns();
    measure("changebags-11-coins-2", 64, start, changebags(11, 2), 0x282520dfe4910b44);
    start = now_ns();
    measure("changebags-11-coins-3", 64, start, changebags(11, 3), 0x243f57eca08b74fb);
    start = now_ns();
    measure("changebags-11-coins-5", 64, start, changebags(11, 5), 0x57b572debd00f4e6);
    start = now_ns();
    measure("changebags-11-coins-7", 64, start, changebags(11, 7), 0x053185d9f7911cb4);
    start = now_ns();
    measure("changebags-19-coins-2", 64, start, changebags(19, 2), 0xd3f4bff6c359310a);
    start = now_ns();
    measure("changebags-19-coins-3", 64, start, changebags(19, 3), 0xc7a42a19dd8f4a65);
    start = now_ns();
    measure("changebags-19-coins-5", 64, start, changebags(19, 5), 0xd3b7781bba43a9c0);
    start = now_ns();
    measure("changebags-19-coins-7", 64, start, changebags(19, 7), 0x5238076af00c936c);
    start = now_ns();
    measure("changebags-31-coins-2", 64, start, changebags(31, 2), 0x7d7f6d3acc37ba01);
    start = now_ns();
    measure("changebags-31-coins-3", 64, start, changebags(31, 3), 0x8e2d002c7a439a7d);
    start = now_ns();
    measure("changebags-31-coins-5", 64, start, changebags(31, 5), 0x74bb93d9fb2d445d);
    start = now_ns();
    measure("changebags-31-coins-7", 64, start, changebags(31, 7), 0xf276e17ea0c2382f);
    start = now_ns();
    measure("changebags-48-coins-2", 64, start, changebags(48, 2), 0xd1aae018908cdfdf);
    start = now_ns();
    measure("changebags-48-coins-3", 64, start, changebags(48, 3), 0x8d470de159235f7a);
    start = now_ns();
    measure("changebags-48-coins-5", 64, start, changebags(48, 5), 0x489d0aab4f33082c);
    start = now_ns();
    measure("changebags-48-coins-7", 64, start, changebags(48, 7), 0x660f32b59463fee7);
}
