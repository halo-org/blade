#define _POSIX_C_SOURCE 200809L
#include "tileways.h"
#include "../timer.h"

static uint64_t tileways(unsigned n, unsigned density) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = tileways_sample(h, i, n, density);
    return h;
}

void bench_tileways(void) {
    uint64_t start;
    start = now_ns();
    measure("tileways-4-density-1", 64, start, tileways(4, 1), 0x78f9e94f80aeb1dc);
    start = now_ns();
    measure("tileways-4-density-3", 64, start, tileways(4, 3), 0x08b232b04b1f36c5);
    start = now_ns();
    measure("tileways-4-density-6", 64, start, tileways(4, 6), 0xbe99105fb24004e9);
    start = now_ns();
    measure("tileways-4-density-12", 64, start, tileways(4, 12), 0xb14d2cda7192c62e);
    start = now_ns();
    measure("tileways-7-density-1", 64, start, tileways(7, 1), 0xeed4602c29d6664d);
    start = now_ns();
    measure("tileways-7-density-3", 64, start, tileways(7, 3), 0x5c18251578527df4);
    start = now_ns();
    measure("tileways-7-density-6", 64, start, tileways(7, 6), 0xf38bdf3dd23af0e7);
    start = now_ns();
    measure("tileways-7-density-12", 64, start, tileways(7, 12), 0xeed4d0644df6e210);
    start = now_ns();
    measure("tileways-11-density-1", 64, start, tileways(11, 1), 0x23c6f1905d85813f);
    start = now_ns();
    measure("tileways-11-density-3", 64, start, tileways(11, 3), 0x42273fcc206691b2);
    start = now_ns();
    measure("tileways-11-density-6", 64, start, tileways(11, 6), 0x194aef786937cc3e);
    start = now_ns();
    measure("tileways-11-density-12", 64, start, tileways(11, 12), 0xf97456b08166cd91);
    start = now_ns();
    measure("tileways-16-density-1", 64, start, tileways(16, 1), 0xbe673fcd5cbe06c5);
    start = now_ns();
    measure("tileways-16-density-3", 64, start, tileways(16, 3), 0xeb013603fbe69e93);
    start = now_ns();
    measure("tileways-16-density-6", 64, start, tileways(16, 6), 0x66cb084e467a9f0a);
    start = now_ns();
    measure("tileways-16-density-12", 64, start, tileways(16, 12), 0x05b5db2741916e12);
}
