#define _POSIX_C_SOURCE 200809L
#include "drybasins.h"
#include "../timer.h"

static uint64_t drybasins(unsigned n, unsigned levels) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = drybasins_sample(h, i, n, levels);
    return h;
}

void bench_drybasins(void) {
    uint64_t start;
    start = now_ns();
    measure("drybasins-3-levels-2", 64, start, drybasins(3, 2), 0x354eb739b7bd8d95);
    start = now_ns();
    measure("drybasins-3-levels-5", 64, start, drybasins(3, 5), 0xe0545a0712a0ee67);
    start = now_ns();
    measure("drybasins-3-levels-9", 64, start, drybasins(3, 9), 0x9b8ae93d55e4bfb1);
    start = now_ns();
    measure("drybasins-3-levels-16", 64, start, drybasins(3, 16), 0xd096b4934145d39a);
    start = now_ns();
    measure("drybasins-4-levels-2", 64, start, drybasins(4, 2), 0x2ee578033d6d8d23);
    start = now_ns();
    measure("drybasins-4-levels-5", 64, start, drybasins(4, 5), 0x82bb325261bfc8b4);
    start = now_ns();
    measure("drybasins-4-levels-9", 64, start, drybasins(4, 9), 0x40bb5686ba88132c);
    start = now_ns();
    measure("drybasins-4-levels-16", 64, start, drybasins(4, 16), 0x73baffdf84752ef3);
    start = now_ns();
    measure("drybasins-6-levels-2", 64, start, drybasins(6, 2), 0xf78a392771a20698);
    start = now_ns();
    measure("drybasins-6-levels-5", 64, start, drybasins(6, 5), 0xec29fd6f0a118a53);
    start = now_ns();
    measure("drybasins-6-levels-9", 64, start, drybasins(6, 9), 0x9610566e63ba1722);
    start = now_ns();
    measure("drybasins-6-levels-16", 64, start, drybasins(6, 16), 0x8a8ec1cc041a499c);
    start = now_ns();
    measure("drybasins-8-levels-2", 64, start, drybasins(8, 2), 0x6089947c8d84ed3a);
    start = now_ns();
    measure("drybasins-8-levels-5", 64, start, drybasins(8, 5), 0xb81b61c23f69f3ae);
    start = now_ns();
    measure("drybasins-8-levels-9", 64, start, drybasins(8, 9), 0xbc91fed89186b5a6);
    start = now_ns();
    measure("drybasins-8-levels-16", 64, start, drybasins(8, 16), 0x67e5f652f9cdea5c);
}
