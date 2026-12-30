#define _POSIX_C_SOURCE 200809L
#include "ropejoins.h"
#include "../timer.h"

static uint64_t ropejoins(unsigned n, unsigned limit) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = ropejoins_sample(h, i, n, limit);
    return h;
}

void bench_ropejoins(void) {
    uint64_t start;
    start = now_ns();
    measure("ropejoins-7-limit-3", 64, start, ropejoins(7, 3), 0x9deb4042060c05b9);
    start = now_ns();
    measure("ropejoins-7-limit-9", 64, start, ropejoins(7, 9), 0x4279d5ed41ed4fd9);
    start = now_ns();
    measure("ropejoins-7-limit-31", 64, start, ropejoins(7, 31), 0x63d2e7447122a44e);
    start = now_ns();
    measure("ropejoins-7-limit-128", 64, start, ropejoins(7, 128), 0xf2571f19105094e1);
    start = now_ns();
    measure("ropejoins-15-limit-3", 64, start, ropejoins(15, 3), 0xaafaeac0495d1e26);
    start = now_ns();
    measure("ropejoins-15-limit-9", 64, start, ropejoins(15, 9), 0xff75d1d23165f5c0);
    start = now_ns();
    measure("ropejoins-15-limit-31", 64, start, ropejoins(15, 31), 0xcf6cf9f90f12b701);
    start = now_ns();
    measure("ropejoins-15-limit-128", 64, start, ropejoins(15, 128), 0x9b49061c4fb737a1);
    start = now_ns();
    measure("ropejoins-33-limit-3", 64, start, ropejoins(33, 3), 0x4ca78cc4e554cbbb);
    start = now_ns();
    measure("ropejoins-33-limit-9", 64, start, ropejoins(33, 9), 0x1fea9c3f1e17f97e);
    start = now_ns();
    measure("ropejoins-33-limit-31", 64, start, ropejoins(33, 31), 0xc5401588bd9bf49b);
    start = now_ns();
    measure("ropejoins-33-limit-128", 64, start, ropejoins(33, 128), 0x33a893f58ef12cf0);
    start = now_ns();
    measure("ropejoins-64-limit-3", 64, start, ropejoins(64, 3), 0x45854a66472d989d);
    start = now_ns();
    measure("ropejoins-64-limit-9", 64, start, ropejoins(64, 9), 0xee885d48ea23f15d);
    start = now_ns();
    measure("ropejoins-64-limit-31", 64, start, ropejoins(64, 31), 0x93ff1e75b9012b1f);
    start = now_ns();
    measure("ropejoins-64-limit-128", 64, start, ropejoins(64, 128), 0xd263a4dda0b6e0bb);
}
