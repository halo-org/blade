#define _POSIX_C_SOURCE 200809L
#include "pulsebands.h"
#include "../timer.h"

static uint64_t pulsebands(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsebands_sample(h, i, n, level);
    return h;
}

void bench_pulsebands(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsebands-7-level-2", 64, start, pulsebands(7, 2), 0xe99a84936427d324);
    start = now_ns();
    measure("pulsebands-7-level-5", 64, start, pulsebands(7, 5), 0x6f800b3a520135b1);
    start = now_ns();
    measure("pulsebands-7-level-9", 64, start, pulsebands(7, 9), 0xd2829de4d71571c0);
    start = now_ns();
    measure("pulsebands-7-level-14", 64, start, pulsebands(7, 14), 0x90cd3c62f16a0c74);
    start = now_ns();
    measure("pulsebands-13-level-2", 64, start, pulsebands(13, 2), 0x3aa0a78dda0293ff);
    start = now_ns();
    measure("pulsebands-13-level-5", 64, start, pulsebands(13, 5), 0xefd34c94a0a726f0);
    start = now_ns();
    measure("pulsebands-13-level-9", 64, start, pulsebands(13, 9), 0xc106e4ca6ca1a5e7);
    start = now_ns();
    measure("pulsebands-13-level-14", 64, start, pulsebands(13, 14), 0x7dafbef01e6f43a1);
    start = now_ns();
    measure("pulsebands-20-level-2", 64, start, pulsebands(20, 2), 0xe18fa564b791df12);
    start = now_ns();
    measure("pulsebands-20-level-5", 64, start, pulsebands(20, 5), 0x6b9ce0923e365572);
    start = now_ns();
    measure("pulsebands-20-level-9", 64, start, pulsebands(20, 9), 0xd61fd35fd499b388);
    start = now_ns();
    measure("pulsebands-20-level-14", 64, start, pulsebands(20, 14), 0xb2f0d9e1f1f73608);
    start = now_ns();
    measure("pulsebands-32-level-2", 64, start, pulsebands(32, 2), 0x101fce2ecde8c52c);
    start = now_ns();
    measure("pulsebands-32-level-5", 64, start, pulsebands(32, 5), 0xd8184967ae6955a8);
    start = now_ns();
    measure("pulsebands-32-level-9", 64, start, pulsebands(32, 9), 0x022917a135da0281);
    start = now_ns();
    measure("pulsebands-32-level-14", 64, start, pulsebands(32, 14), 0x348d509ceaf26e9d);
}
