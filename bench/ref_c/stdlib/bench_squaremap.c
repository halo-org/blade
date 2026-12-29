#define _POSIX_C_SOURCE 200809L
#include "squaremap.h"
#include "../timer.h"

static uint64_t squaremap(unsigned n, unsigned density) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = squaremap_sample(h, i, n, density);
    return h;
}

void bench_squaremap(void) {
    uint64_t start;
    start = now_ns();
    measure("squaremap-3-density-4", 64, start, squaremap(3, 4), 0xc943b07eadb14c02);
    start = now_ns();
    measure("squaremap-3-density-8", 64, start, squaremap(3, 8), 0xd0d3f8a4d5156971);
    start = now_ns();
    measure("squaremap-3-density-12", 64, start, squaremap(3, 12), 0xd96fa85eb2955b6f);
    start = now_ns();
    measure("squaremap-3-density-15", 64, start, squaremap(3, 15), 0xb9ed9d1b96e53599);
    start = now_ns();
    measure("squaremap-5-density-4", 64, start, squaremap(5, 4), 0x5b0db01a37580222);
    start = now_ns();
    measure("squaremap-5-density-8", 64, start, squaremap(5, 8), 0x4f4270c5fe0f081f);
    start = now_ns();
    measure("squaremap-5-density-12", 64, start, squaremap(5, 12), 0x50cdf6485cbcb3ea);
    start = now_ns();
    measure("squaremap-5-density-15", 64, start, squaremap(5, 15), 0xa52cb4d18e944683);
    start = now_ns();
    measure("squaremap-7-density-4", 64, start, squaremap(7, 4), 0x8640ddc9613b9d37);
    start = now_ns();
    measure("squaremap-7-density-8", 64, start, squaremap(7, 8), 0xd7a5d4872a46935c);
    start = now_ns();
    measure("squaremap-7-density-12", 64, start, squaremap(7, 12), 0x7707421e4eee15ab);
    start = now_ns();
    measure("squaremap-7-density-15", 64, start, squaremap(7, 15), 0x3af988a8ee14548c);
    start = now_ns();
    measure("squaremap-8-density-4", 64, start, squaremap(8, 4), 0x7b747c3a6f649213);
    start = now_ns();
    measure("squaremap-8-density-8", 64, start, squaremap(8, 8), 0xff878523c76b8d91);
    start = now_ns();
    measure("squaremap-8-density-12", 64, start, squaremap(8, 12), 0x085d9c03d47b8e3d);
    start = now_ns();
    measure("squaremap-8-density-15", 64, start, squaremap(8, 15), 0xfc6032c27865df3c);
}
