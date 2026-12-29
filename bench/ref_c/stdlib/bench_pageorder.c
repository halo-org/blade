#define _POSIX_C_SOURCE 200809L
#include "pageorder.h"
#include "../timer.h"

static uint64_t pageorder(unsigned take, unsigned period) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pageorder_sample(h, i, take, period);
    return h;
}

void bench_pageorder(void) {
    uint64_t start;
    start = now_ns();
    measure("lease-1-period-1", 64, start, pageorder(1, 1), 0xb1388dd06d6f9401);
    start = now_ns();
    measure("lease-1-period-7", 64, start, pageorder(1, 7), 0x10bd6bf26924c938);
    start = now_ns();
    measure("lease-1-period-31", 64, start, pageorder(1, 31), 0xbdc916ea18806d74);
    start = now_ns();
    measure("lease-1-period-67", 64, start, pageorder(1, 67), 0xe5b4dc62008120c2);
    start = now_ns();
    measure("lease-17-period-1", 64, start, pageorder(17, 1), 0x41b0f450893e3e01);
    start = now_ns();
    measure("lease-17-period-7", 64, start, pageorder(17, 7), 0xfe92bce5889da44d);
    start = now_ns();
    measure("lease-17-period-31", 64, start, pageorder(17, 31), 0x8bc1c933984584a4);
    start = now_ns();
    measure("lease-17-period-67", 64, start, pageorder(17, 67), 0x718448777eddb57b);
    start = now_ns();
    measure("lease-32-period-1", 64, start, pageorder(32, 1), 0xb4b8ee2e7d094101);
    start = now_ns();
    measure("lease-32-period-7", 64, start, pageorder(32, 7), 0x22c38fc3b1b1f7a1);
    start = now_ns();
    measure("lease-32-period-31", 64, start, pageorder(32, 31), 0x5a6aeadc16081dbf);
    start = now_ns();
    measure("lease-32-period-67", 64, start, pageorder(32, 67), 0xc8f83c641dde5f88);
    start = now_ns();
    measure("lease-63-period-1", 64, start, pageorder(63, 1), 0xb64d1824fae64401);
    start = now_ns();
    measure("lease-63-period-7", 64, start, pageorder(63, 7), 0x5696b46a82d8ed44);
    start = now_ns();
    measure("lease-63-period-31", 64, start, pageorder(63, 31), 0xeb8be63b6ecef812);
    start = now_ns();
    measure("lease-63-period-67", 64, start, pageorder(63, 67), 0xc3c4f316e31b1b0e);
}
