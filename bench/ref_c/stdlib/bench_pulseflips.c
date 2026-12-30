#define _POSIX_C_SOURCE 200809L
#include "pulseflips.h"
#include "../timer.h"

static uint64_t pulseflips(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulseflips_sample(h, i, n, level);
    return h;
}

void bench_pulseflips(void) {
    uint64_t start;
    start = now_ns();
    measure("pulseflips-7-level-2", 64, start, pulseflips(7, 2), 0x2bb8c5b07cab7686);
    start = now_ns();
    measure("pulseflips-7-level-5", 64, start, pulseflips(7, 5), 0xb348742f27d8984b);
    start = now_ns();
    measure("pulseflips-7-level-9", 64, start, pulseflips(7, 9), 0x45b7af5ecaeb0d92);
    start = now_ns();
    measure("pulseflips-7-level-14", 64, start, pulseflips(7, 14), 0x0b1f973216d53e9d);
    start = now_ns();
    measure("pulseflips-13-level-2", 64, start, pulseflips(13, 2), 0x80c83ad9d2adc86f);
    start = now_ns();
    measure("pulseflips-13-level-5", 64, start, pulseflips(13, 5), 0x85cdf3937d08fbba);
    start = now_ns();
    measure("pulseflips-13-level-9", 64, start, pulseflips(13, 9), 0x345322e223bbd617);
    start = now_ns();
    measure("pulseflips-13-level-14", 64, start, pulseflips(13, 14), 0xc7ca2b3e61746f6a);
    start = now_ns();
    measure("pulseflips-20-level-2", 64, start, pulseflips(20, 2), 0xb8f6311248508ec3);
    start = now_ns();
    measure("pulseflips-20-level-5", 64, start, pulseflips(20, 5), 0x94a8247f7fbda995);
    start = now_ns();
    measure("pulseflips-20-level-9", 64, start, pulseflips(20, 9), 0x98f1672859f92916);
    start = now_ns();
    measure("pulseflips-20-level-14", 64, start, pulseflips(20, 14), 0x81fb6dca5ae531cc);
    start = now_ns();
    measure("pulseflips-32-level-2", 64, start, pulseflips(32, 2), 0x94dd37eebe9d1408);
    start = now_ns();
    measure("pulseflips-32-level-5", 64, start, pulseflips(32, 5), 0x5f1d77d34a853b41);
    start = now_ns();
    measure("pulseflips-32-level-9", 64, start, pulseflips(32, 9), 0x064345d9481f94b2);
    start = now_ns();
    measure("pulseflips-32-level-14", 64, start, pulseflips(32, 14), 0x9bb7410efcf28a7b);
}
