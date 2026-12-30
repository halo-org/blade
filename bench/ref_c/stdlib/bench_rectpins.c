#define _POSIX_C_SOURCE 200809L
#include "rectpins.h"
#include "../timer.h"

static uint64_t rectpins(unsigned n, unsigned density) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = rectpins_sample(h, i, n, density);
    return h;
}

void bench_rectpins(void) {
    uint64_t start;
    start = now_ns();
    measure("rectpins-3-density-1", 64, start, rectpins(3, 1), 0x3315fe022e547393);
    start = now_ns();
    measure("rectpins-3-density-5", 64, start, rectpins(3, 5), 0x015f319b13ce8cda);
    start = now_ns();
    measure("rectpins-3-density-11", 64, start, rectpins(3, 11), 0x1183a9305d4dee5a);
    start = now_ns();
    measure("rectpins-3-density-15", 64, start, rectpins(3, 15), 0xf37e6f037971e040);
    start = now_ns();
    measure("rectpins-4-density-1", 64, start, rectpins(4, 1), 0x7da2ee60131054c7);
    start = now_ns();
    measure("rectpins-4-density-5", 64, start, rectpins(4, 5), 0x56116a2d982355e3);
    start = now_ns();
    measure("rectpins-4-density-11", 64, start, rectpins(4, 11), 0xf066be2a3fe6f93e);
    start = now_ns();
    measure("rectpins-4-density-15", 64, start, rectpins(4, 15), 0x70ebaff45ba92352);
    start = now_ns();
    measure("rectpins-6-density-1", 64, start, rectpins(6, 1), 0x00ef8e732756f47f);
    start = now_ns();
    measure("rectpins-6-density-5", 64, start, rectpins(6, 5), 0x7732162c980f647b);
    start = now_ns();
    measure("rectpins-6-density-11", 64, start, rectpins(6, 11), 0x81ba5824373860ca);
    start = now_ns();
    measure("rectpins-6-density-15", 64, start, rectpins(6, 15), 0x481ff6f1520c6b75);
    start = now_ns();
    measure("rectpins-8-density-1", 64, start, rectpins(8, 1), 0x4c3e2fb8676b489c);
    start = now_ns();
    measure("rectpins-8-density-5", 64, start, rectpins(8, 5), 0x30e6b40a539ddd1b);
    start = now_ns();
    measure("rectpins-8-density-11", 64, start, rectpins(8, 11), 0x566487dc7215b13d);
    start = now_ns();
    measure("rectpins-8-density-15", 64, start, rectpins(8, 15), 0xad7059f0ba66c995);
}
