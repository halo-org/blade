#define _POSIX_C_SOURCE 200809L
#include "pulseperms.h"
#include "../timer.h"

static uint64_t pulseperms(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulseperms_sample(h, i, n, level);
    return h;
}

void bench_pulseperms(void) {
    uint64_t start;
    start = now_ns();
    measure("pulseperms-7-level-2", 64, start, pulseperms(7, 2), 0x0edfecdba2598b42);
    start = now_ns();
    measure("pulseperms-7-level-5", 64, start, pulseperms(7, 5), 0x42002434791d9b10);
    start = now_ns();
    measure("pulseperms-7-level-9", 64, start, pulseperms(7, 9), 0xd8205fe2c8f8a361);
    start = now_ns();
    measure("pulseperms-7-level-14", 64, start, pulseperms(7, 14), 0x597e06dd73d374ca);
    start = now_ns();
    measure("pulseperms-13-level-2", 64, start, pulseperms(13, 2), 0x6b0572bbd3f98e07);
    start = now_ns();
    measure("pulseperms-13-level-5", 64, start, pulseperms(13, 5), 0x9aec75bea656f0da);
    start = now_ns();
    measure("pulseperms-13-level-9", 64, start, pulseperms(13, 9), 0xe334485ff3d0b0c3);
    start = now_ns();
    measure("pulseperms-13-level-14", 64, start, pulseperms(13, 14), 0xb8de09307f37d95d);
    start = now_ns();
    measure("pulseperms-20-level-2", 64, start, pulseperms(20, 2), 0x01fef447b6bc23aa);
    start = now_ns();
    measure("pulseperms-20-level-5", 64, start, pulseperms(20, 5), 0xdff32739f61fd6d6);
    start = now_ns();
    measure("pulseperms-20-level-9", 64, start, pulseperms(20, 9), 0x872705e3b033fe4a);
    start = now_ns();
    measure("pulseperms-20-level-14", 64, start, pulseperms(20, 14), 0x5e51b0b07bc028cc);
    start = now_ns();
    measure("pulseperms-32-level-2", 64, start, pulseperms(32, 2), 0x1d8758b42de79065);
    start = now_ns();
    measure("pulseperms-32-level-5", 64, start, pulseperms(32, 5), 0xa6a164cc7e35ab05);
    start = now_ns();
    measure("pulseperms-32-level-9", 64, start, pulseperms(32, 9), 0xd6c8ed3f89ba2637);
    start = now_ns();
    measure("pulseperms-32-level-14", 64, start, pulseperms(32, 14), 0xdf444fd932e21eaf);
}
