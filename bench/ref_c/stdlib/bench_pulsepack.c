#define _POSIX_C_SOURCE 200809L
#include "pulsepack.h"
#include "../timer.h"

static uint64_t pulsepack(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsepack_sample(h, i, n, level);
    return h;
}

void bench_pulsepack(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsepack-7-level-2", 64, start, pulsepack(7, 2), 0x033ca0ce92498ac9);
    start = now_ns();
    measure("pulsepack-7-level-5", 64, start, pulsepack(7, 5), 0x1c4ea45b69c9f678);
    start = now_ns();
    measure("pulsepack-7-level-9", 64, start, pulsepack(7, 9), 0x8e198915b97b0f5f);
    start = now_ns();
    measure("pulsepack-7-level-14", 64, start, pulsepack(7, 14), 0xe04397ff93e14bc2);
    start = now_ns();
    measure("pulsepack-13-level-2", 64, start, pulsepack(13, 2), 0x66706bd8738c8ba1);
    start = now_ns();
    measure("pulsepack-13-level-5", 64, start, pulsepack(13, 5), 0x5ed01a784f914687);
    start = now_ns();
    measure("pulsepack-13-level-9", 64, start, pulsepack(13, 9), 0x5af6fc589c852fa7);
    start = now_ns();
    measure("pulsepack-13-level-14", 64, start, pulsepack(13, 14), 0x1b90315a295070e6);
    start = now_ns();
    measure("pulsepack-20-level-2", 64, start, pulsepack(20, 2), 0x28d0782b08a55815);
    start = now_ns();
    measure("pulsepack-20-level-5", 64, start, pulsepack(20, 5), 0xc4856542d748a243);
    start = now_ns();
    measure("pulsepack-20-level-9", 64, start, pulsepack(20, 9), 0x53d1f40b404a9a24);
    start = now_ns();
    measure("pulsepack-20-level-14", 64, start, pulsepack(20, 14), 0x625df91c8e84fbe8);
    start = now_ns();
    measure("pulsepack-32-level-2", 64, start, pulsepack(32, 2), 0x232ce1eaf8566255);
    start = now_ns();
    measure("pulsepack-32-level-5", 64, start, pulsepack(32, 5), 0x326bd34e5ad02393);
    start = now_ns();
    measure("pulsepack-32-level-9", 64, start, pulsepack(32, 9), 0xaca9673261963952);
    start = now_ns();
    measure("pulsepack-32-level-14", 64, start, pulsepack(32, 14), 0x3440bf21cb583894);
}
