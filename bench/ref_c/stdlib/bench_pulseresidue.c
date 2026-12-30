#define _POSIX_C_SOURCE 200809L
#include "pulseresidue.h"
#include "../timer.h"

static uint64_t pulseresidue(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulseresidue_sample(h, i, n, level);
    return h;
}

void bench_pulseresidue(void) {
    uint64_t start;
    start = now_ns();
    measure("pulseresidue-7-level-2", 64, start, pulseresidue(7, 2), 0x0811202384390ad6);
    start = now_ns();
    measure("pulseresidue-7-level-5", 64, start, pulseresidue(7, 5), 0x10b01e72efdfca45);
    start = now_ns();
    measure("pulseresidue-7-level-9", 64, start, pulseresidue(7, 9), 0x9882250086519d9e);
    start = now_ns();
    measure("pulseresidue-7-level-14", 64, start, pulseresidue(7, 14), 0xe42d0628519c2dd8);
    start = now_ns();
    measure("pulseresidue-13-level-2", 64, start, pulseresidue(13, 2), 0xcf685df6d7afadcf);
    start = now_ns();
    measure("pulseresidue-13-level-5", 64, start, pulseresidue(13, 5), 0xffe2c3f487d01cb9);
    start = now_ns();
    measure("pulseresidue-13-level-9", 64, start, pulseresidue(13, 9), 0xaa870852885cc725);
    start = now_ns();
    measure("pulseresidue-13-level-14", 64, start, pulseresidue(13, 14), 0xd7ffaaebb89c78c5);
    start = now_ns();
    measure("pulseresidue-20-level-2", 64, start, pulseresidue(20, 2), 0x307b7bfae500be1a);
    start = now_ns();
    measure("pulseresidue-20-level-5", 64, start, pulseresidue(20, 5), 0x43abaece56d45694);
    start = now_ns();
    measure("pulseresidue-20-level-9", 64, start, pulseresidue(20, 9), 0x80a580ab68245725);
    start = now_ns();
    measure("pulseresidue-20-level-14", 64, start, pulseresidue(20, 14), 0xa0ba8378ebd9ed66);
    start = now_ns();
    measure("pulseresidue-32-level-2", 64, start, pulseresidue(32, 2), 0x98469a908449f8dd);
    start = now_ns();
    measure("pulseresidue-32-level-5", 64, start, pulseresidue(32, 5), 0x00e1c0a4eb2a1452);
    start = now_ns();
    measure("pulseresidue-32-level-9", 64, start, pulseresidue(32, 9), 0x7261bf76855c5736);
    start = now_ns();
    measure("pulseresidue-32-level-14", 64, start, pulseresidue(32, 14), 0xe41c9d1103a41cc9);
}
