#define _POSIX_C_SOURCE 200809L
#include "overlays.h"
#include "../timer.h"

static uint64_t overlays(uint64_t x, uint64_t y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) h = overlays_sample(h, i, x, y);
    return h;
}

void bench_overlays(void) {
    uint64_t start;
    start = now_ns();
    measure("route6-63-cap-1", 128, start, overlays(63, 1), 0x597ea0137d49da01);
    start = now_ns();
    measure("route6-63-cap-2", 128, start, overlays(63, 2), 0xc74564428a128901);
    start = now_ns();
    measure("route6-63-cap-3", 128, start, overlays(63, 3), 0x6d09daa0faa06e01);
    start = now_ns();
    measure("route6-63-cap-4", 128, start, overlays(63, 4), 0xbf0123429ed1101);
    start = now_ns();
    measure("route6-64-cap-1", 128, start, overlays(64, 1), 0x4d2c739b71d6ca01);
    start = now_ns();
    measure("route6-64-cap-2", 128, start, overlays(64, 2), 0x1230d94d77704501);
    start = now_ns();
    measure("route6-64-cap-3", 128, start, overlays(64, 3), 0x22df8817a01edd01);
    start = now_ns();
    measure("route6-64-cap-4", 128, start, overlays(64, 4), 0x36fa810f92b31701);
    start = now_ns();
    measure("route6-65-cap-1", 128, start, overlays(65, 1), 0x38e999deddec7f01);
    start = now_ns();
    measure("route6-65-cap-2", 128, start, overlays(65, 2), 0x716828e0959f0401);
    start = now_ns();
    measure("route6-65-cap-3", 128, start, overlays(65, 3), 0x60aa5497df67f001);
    start = now_ns();
    measure("route6-65-cap-4", 128, start, overlays(65, 4), 0xf68f81729249c501);
    start = now_ns();
    measure("route6-127-cap-1", 128, start, overlays(127, 1), 0x7c2fb4b1b0d47c01);
    start = now_ns();
    measure("route6-127-cap-2", 128, start, overlays(127, 2), 0xc027e2f45736d001);
    start = now_ns();
    measure("route6-127-cap-3", 128, start, overlays(127, 3), 0xec9dcb3ad67a9b01);
    start = now_ns();
    measure("route6-127-cap-4", 128, start, overlays(127, 4), 0xca26e93cb7d82e01);
}
