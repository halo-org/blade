#define _POSIX_C_SOURCE 200809L
#include "catchment.h"
#include "../timer.h"

static uint64_t catchment(unsigned n, unsigned levels) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = catchment_sample(h, i, n, levels);
    return h;
}

void bench_catchment(void) {
    uint64_t start;
    start = now_ns();
    measure("catchment-8-levels-2", 64, start, catchment(8, 2), 0x390dd9b4bb010ebc);
    start = now_ns();
    measure("catchment-8-levels-5", 64, start, catchment(8, 5), 0xeca1e7dec9481849);
    start = now_ns();
    measure("catchment-8-levels-17", 64, start, catchment(8, 17), 0x3ae920805d5be8bd);
    start = now_ns();
    measure("catchment-8-levels-64", 64, start, catchment(8, 64), 0x9d66a0a767807f07);
    start = now_ns();
    measure("catchment-21-levels-2", 64, start, catchment(21, 2), 0x5a97dc156bbab360);
    start = now_ns();
    measure("catchment-21-levels-5", 64, start, catchment(21, 5), 0x5ff8391e49c20738);
    start = now_ns();
    measure("catchment-21-levels-17", 64, start, catchment(21, 17), 0x3e0e0dfe32b51cca);
    start = now_ns();
    measure("catchment-21-levels-64", 64, start, catchment(21, 64), 0xae706ed5dc654ab1);
    start = now_ns();
    measure("catchment-37-levels-2", 64, start, catchment(37, 2), 0x310f8695121ec917);
    start = now_ns();
    measure("catchment-37-levels-5", 64, start, catchment(37, 5), 0x6a34d75166bf981b);
    start = now_ns();
    measure("catchment-37-levels-17", 64, start, catchment(37, 17), 0x6cdc4fb9f782da45);
    start = now_ns();
    measure("catchment-37-levels-64", 64, start, catchment(37, 64), 0xda5760496bd303d7);
    start = now_ns();
    measure("catchment-64-levels-2", 64, start, catchment(64, 2), 0xd3d3881079d264b4);
    start = now_ns();
    measure("catchment-64-levels-5", 64, start, catchment(64, 5), 0x83910d149c0dd9ed);
    start = now_ns();
    measure("catchment-64-levels-17", 64, start, catchment(64, 17), 0x7f9bb2adf802523a);
    start = now_ns();
    measure("catchment-64-levels-64", 64, start, catchment(64, 64), 0x69c5120ac949766d);
}
