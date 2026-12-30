#define _POSIX_C_SOURCE 200809L
#include "quadloops.h"
#include "../timer.h"

static uint64_t quadloops(unsigned n, unsigned density) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = quadloops_sample(h, i, n, density);
    return h;
}

void bench_quadloops(void) {
    uint64_t start;
    start = now_ns();
    measure("quadloops-5-density-3", 64, start, quadloops(5, 3), 0x8dad933ad64b882e);
    start = now_ns();
    measure("quadloops-5-density-7", 64, start, quadloops(5, 7), 0x263c97efc6adc947);
    start = now_ns();
    measure("quadloops-5-density-11", 64, start, quadloops(5, 11), 0xc381a6f728b47e66);
    start = now_ns();
    measure("quadloops-5-density-15", 64, start, quadloops(5, 15), 0xfd6af406a1c1f316);
    start = now_ns();
    measure("quadloops-8-density-3", 64, start, quadloops(8, 3), 0xe5660d6f64fb2584);
    start = now_ns();
    measure("quadloops-8-density-7", 64, start, quadloops(8, 7), 0x649f9bbff54b40fd);
    start = now_ns();
    measure("quadloops-8-density-11", 64, start, quadloops(8, 11), 0x67dd41752bd5149e);
    start = now_ns();
    measure("quadloops-8-density-15", 64, start, quadloops(8, 15), 0x584bfe57aa4cbab9);
    start = now_ns();
    measure("quadloops-11-density-3", 64, start, quadloops(11, 3), 0x9f709b62ee0c5a89);
    start = now_ns();
    measure("quadloops-11-density-7", 64, start, quadloops(11, 7), 0x05e88be85ef6c861);
    start = now_ns();
    measure("quadloops-11-density-11", 64, start, quadloops(11, 11), 0x116491826e532b9c);
    start = now_ns();
    measure("quadloops-11-density-15", 64, start, quadloops(11, 15), 0x3257967c65fac786);
    start = now_ns();
    measure("quadloops-15-density-3", 64, start, quadloops(15, 3), 0xda8d76e2317bc7e8);
    start = now_ns();
    measure("quadloops-15-density-7", 64, start, quadloops(15, 7), 0xff552035e634f31b);
    start = now_ns();
    measure("quadloops-15-density-11", 64, start, quadloops(15, 11), 0x1a578d17cb8bc275);
    start = now_ns();
    measure("quadloops-15-density-15", 64, start, quadloops(15, 15), 0x4e619c049d90fdb2);
}
