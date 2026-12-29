#define _POSIX_C_SOURCE 200809L
#include "refills.h"
#include "../timer.h"

static uint64_t refills(size_t width, unsigned stride) {
    uint64_t h = 1;
    for (unsigned seed = 0; seed < 128; ++seed)
        h = refill_bits(h, width, stride, seed);
    return h;
}

void bench_refills(void) {
    uint64_t start;
    start = now_ns();
    measure("bit-refill-1-stride-1", 128, start, refills(1, 1), 0x919fc5ac2d018d7d);
    start = now_ns();
    measure("bit-refill-1-stride-5", 128, start, refills(1, 5), 0xbc14919eab17a033);
    start = now_ns();
    measure("bit-refill-1-stride-32", 128, start, refills(1, 32), 0x29f8b748e6dce571);
    start = now_ns();
    measure("bit-refill-1-stride-65", 128, start, refills(1, 65), 0x8daf72afada0e17f);
    start = now_ns();
    measure("bit-refill-2-stride-1", 128, start, refills(2, 1), 0x871448f52ba2d5c8);
    start = now_ns();
    measure("bit-refill-2-stride-5", 128, start, refills(2, 5), 0x4004333322c18e3e);
    start = now_ns();
    measure("bit-refill-2-stride-32", 128, start, refills(2, 32), 0x36a619bb7df90a5f);
    start = now_ns();
    measure("bit-refill-2-stride-65", 128, start, refills(2, 65), 0xbe5848961320db28);
    start = now_ns();
    measure("bit-refill-3-stride-1", 128, start, refills(3, 1), 0xf139c850730fe401);
    start = now_ns();
    measure("bit-refill-3-stride-5", 128, start, refills(3, 5), 0x31d216a0af9faa13);
    start = now_ns();
    measure("bit-refill-3-stride-32", 128, start, refills(3, 32), 0xb37b2ef3f313ef79);
    start = now_ns();
    measure("bit-refill-3-stride-65", 128, start, refills(3, 65), 0xfc396fb4fdd875db);
    start = now_ns();
    measure("bit-refill-8-stride-1", 128, start, refills(8, 1), 0xff9bb466467d6a01);
    start = now_ns();
    measure("bit-refill-8-stride-5", 128, start, refills(8, 5), 0x38ed860808b7f001);
    start = now_ns();
    measure("bit-refill-8-stride-32", 128, start, refills(8, 32), 0xdca8697d87774323);
    start = now_ns();
    measure("bit-refill-8-stride-65", 128, start, refills(8, 65), 0xd5c7e11568f9be89);
}
