#define _POSIX_C_SOURCE 200809L
#include "hillpaths.h"
#include "../timer.h"

static uint64_t hillpaths(unsigned n, unsigned levels) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = hillpaths_sample(h, i, n, levels);
    return h;
}

void bench_hillpaths(void) {
    uint64_t start;
    start = now_ns();
    measure("hillpaths-3-levels-2", 64, start, hillpaths(3, 2), 0xc409a55a920e16f3);
    start = now_ns();
    measure("hillpaths-3-levels-5", 64, start, hillpaths(3, 5), 0x74c73acaa533ceb2);
    start = now_ns();
    measure("hillpaths-3-levels-13", 64, start, hillpaths(3, 13), 0x6e89f50003fdd26b);
    start = now_ns();
    measure("hillpaths-3-levels-32", 64, start, hillpaths(3, 32), 0xb2df9bafd56ed521);
    start = now_ns();
    measure("hillpaths-4-levels-2", 64, start, hillpaths(4, 2), 0xb9d82541e86c6500);
    start = now_ns();
    measure("hillpaths-4-levels-5", 64, start, hillpaths(4, 5), 0x0b6d5153acb8c627);
    start = now_ns();
    measure("hillpaths-4-levels-13", 64, start, hillpaths(4, 13), 0xab987af44e85a8ae);
    start = now_ns();
    measure("hillpaths-4-levels-32", 64, start, hillpaths(4, 32), 0x3ef9b789bb6f96ee);
    start = now_ns();
    measure("hillpaths-6-levels-2", 64, start, hillpaths(6, 2), 0x8b5b6f1da898570a);
    start = now_ns();
    measure("hillpaths-6-levels-5", 64, start, hillpaths(6, 5), 0xa7f490a97e0da13d);
    start = now_ns();
    measure("hillpaths-6-levels-13", 64, start, hillpaths(6, 13), 0x03a00d9996e8b464);
    start = now_ns();
    measure("hillpaths-6-levels-32", 64, start, hillpaths(6, 32), 0x37271a54797d7b3b);
    start = now_ns();
    measure("hillpaths-8-levels-2", 64, start, hillpaths(8, 2), 0x23fdb32c16349b62);
    start = now_ns();
    measure("hillpaths-8-levels-5", 64, start, hillpaths(8, 5), 0xe58085c6226c11e6);
    start = now_ns();
    measure("hillpaths-8-levels-13", 64, start, hillpaths(8, 13), 0xc46aea1cf17b4f2e);
    start = now_ns();
    measure("hillpaths-8-levels-32", 64, start, hillpaths(8, 32), 0xf2b17e003e237433);
}
