#define _POSIX_C_SOURCE 200809L
#include "pulsemedians.h"
#include "../timer.h"

static uint64_t pulsemedians(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsemedians_sample(h, i, n, level);
    return h;
}

void bench_pulsemedians(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsemedians-6-level-1", 64, start, pulsemedians(6, 1), 0xd63e3d08020d490b);
    start = now_ns();
    measure("pulsemedians-6-level-4", 64, start, pulsemedians(6, 4), 0xcc1ebe1e1c120a9d);
    start = now_ns();
    measure("pulsemedians-6-level-10", 64, start, pulsemedians(6, 10), 0xc3473e8f8c0daae5);
    start = now_ns();
    measure("pulsemedians-6-level-15", 64, start, pulsemedians(6, 15), 0x2c5ab2ad7de89583);
    start = now_ns();
    measure("pulsemedians-11-level-1", 64, start, pulsemedians(11, 1), 0x4651c0d965a11772);
    start = now_ns();
    measure("pulsemedians-11-level-4", 64, start, pulsemedians(11, 4), 0x63459300cd70f604);
    start = now_ns();
    measure("pulsemedians-11-level-10", 64, start, pulsemedians(11, 10), 0xc32cf4d308f6f037);
    start = now_ns();
    measure("pulsemedians-11-level-15", 64, start, pulsemedians(11, 15), 0x6db90e7ebef12d93);
    start = now_ns();
    measure("pulsemedians-19-level-1", 64, start, pulsemedians(19, 1), 0xec140e656ddaf42d);
    start = now_ns();
    measure("pulsemedians-19-level-4", 64, start, pulsemedians(19, 4), 0xde9f04f0f09e7994);
    start = now_ns();
    measure("pulsemedians-19-level-10", 64, start, pulsemedians(19, 10), 0xb17c95dbe613f9c0);
    start = now_ns();
    measure("pulsemedians-19-level-15", 64, start, pulsemedians(19, 15), 0x68d343b75c0878a1);
    start = now_ns();
    measure("pulsemedians-32-level-1", 64, start, pulsemedians(32, 1), 0x2cbc2375b5bef01c);
    start = now_ns();
    measure("pulsemedians-32-level-4", 64, start, pulsemedians(32, 4), 0x6e2c074c03e34b37);
    start = now_ns();
    measure("pulsemedians-32-level-10", 64, start, pulsemedians(32, 10), 0xdc385ee2be011541);
    start = now_ns();
    measure("pulsemedians-32-level-15", 64, start, pulsemedians(32, 15), 0x15c6a0d8ddcb61fb);
}
