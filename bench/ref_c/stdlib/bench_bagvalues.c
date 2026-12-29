#define _POSIX_C_SOURCE 200809L
#include "bagvalues.h"
#include "../timer.h"

static uint64_t bagvalues(unsigned n, unsigned capacity) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = bagvalues_sample(h, i, n, capacity);
    return h;
}

void bench_bagvalues(void) {
    uint64_t start;
    start = now_ns();
    measure("bag-5-cap-9", 64, start, bagvalues(5, 9), 0xc4fdb1bfb2ab9c04);
    start = now_ns();
    measure("bag-5-cap-27", 64, start, bagvalues(5, 27), 0xd9937674f6ead017);
    start = now_ns();
    measure("bag-5-cap-50", 64, start, bagvalues(5, 50), 0x4c8e18ca9f9fa48f);
    start = now_ns();
    measure("bag-5-cap-80", 64, start, bagvalues(5, 80), 0x59891141b478900d);
    start = now_ns();
    measure("bag-9-cap-9", 64, start, bagvalues(9, 9), 0xcb5c68885b4546ed);
    start = now_ns();
    measure("bag-9-cap-27", 64, start, bagvalues(9, 27), 0x972addb2f3595b8f);
    start = now_ns();
    measure("bag-9-cap-50", 64, start, bagvalues(9, 50), 0xdb30e25b6f4dbdf8);
    start = now_ns();
    measure("bag-9-cap-80", 64, start, bagvalues(9, 80), 0xfb902efd84fd9a43);
    start = now_ns();
    measure("bag-15-cap-9", 64, start, bagvalues(15, 9), 0xb9323839a033db84);
    start = now_ns();
    measure("bag-15-cap-27", 64, start, bagvalues(15, 27), 0x84fff5dd853ec6d8);
    start = now_ns();
    measure("bag-15-cap-50", 64, start, bagvalues(15, 50), 0xaa37e782f548b4e5);
    start = now_ns();
    measure("bag-15-cap-80", 64, start, bagvalues(15, 80), 0x759ce9b65daea820);
    start = now_ns();
    measure("bag-24-cap-9", 64, start, bagvalues(24, 9), 0x95cba4c002071682);
    start = now_ns();
    measure("bag-24-cap-27", 64, start, bagvalues(24, 27), 0x3266590fc9464d85);
    start = now_ns();
    measure("bag-24-cap-50", 64, start, bagvalues(24, 50), 0xafcf9154a2f52566);
    start = now_ns();
    measure("bag-24-cap-80", 64, start, bagvalues(24, 80), 0x4d2036911ac632e6);
}
