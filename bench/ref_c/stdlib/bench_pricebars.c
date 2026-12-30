#define _POSIX_C_SOURCE 200809L
#include "pricebars.h"
#include "../timer.h"

static uint64_t pricebars(unsigned n, unsigned levels) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pricebars_sample(h, i, n, levels);
    return h;
}

void bench_pricebars(void) {
    uint64_t start;
    start = now_ns();
    measure("pricebars-8-levels-2", 64, start, pricebars(8, 2), 0xf33395e69cc930b3);
    start = now_ns();
    measure("pricebars-8-levels-7", 64, start, pricebars(8, 7), 0x4c0cca3357631a12);
    start = now_ns();
    measure("pricebars-8-levels-31", 64, start, pricebars(8, 31), 0xf7518cf2b2ffbea8);
    start = now_ns();
    measure("pricebars-8-levels-256", 64, start, pricebars(8, 256), 0x846b55026ecb21d3);
    start = now_ns();
    measure("pricebars-17-levels-2", 64, start, pricebars(17, 2), 0xbde9de9d3752a1e4);
    start = now_ns();
    measure("pricebars-17-levels-7", 64, start, pricebars(17, 7), 0x076aea9850c33868);
    start = now_ns();
    measure("pricebars-17-levels-31", 64, start, pricebars(17, 31), 0x1a08fbc216e93f44);
    start = now_ns();
    measure("pricebars-17-levels-256", 64, start, pricebars(17, 256), 0x0676033c4020b61b);
    start = now_ns();
    measure("pricebars-35-levels-2", 64, start, pricebars(35, 2), 0xa57788ef74d80867);
    start = now_ns();
    measure("pricebars-35-levels-7", 64, start, pricebars(35, 7), 0x0643519e7155cdba);
    start = now_ns();
    measure("pricebars-35-levels-31", 64, start, pricebars(35, 31), 0x8d7c258324fa124a);
    start = now_ns();
    measure("pricebars-35-levels-256", 64, start, pricebars(35, 256), 0xfb6d01d7b0ec811e);
    start = now_ns();
    measure("pricebars-64-levels-2", 64, start, pricebars(64, 2), 0xa54b42d21c5f9d07);
    start = now_ns();
    measure("pricebars-64-levels-7", 64, start, pricebars(64, 7), 0x9c24f0927b5a73c2);
    start = now_ns();
    measure("pricebars-64-levels-31", 64, start, pricebars(64, 31), 0xd2cd49cdcb1e0f06);
    start = now_ns();
    measure("pricebars-64-levels-256", 64, start, pricebars(64, 256), 0x23f906f53326d238);
}
