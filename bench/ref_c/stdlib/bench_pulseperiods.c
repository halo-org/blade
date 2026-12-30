#define _POSIX_C_SOURCE 200809L
#include "pulseperiods.h"
#include "../timer.h"

static uint64_t pulseperiods(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulseperiods_sample(h, i, n, level);
    return h;
}

void bench_pulseperiods(void) {
    uint64_t start;
    start = now_ns();
    measure("pulseperiods-7-level-2", 64, start, pulseperiods(7, 2), 0x0499bb7fc3d881ff);
    start = now_ns();
    measure("pulseperiods-7-level-5", 64, start, pulseperiods(7, 5), 0xa001466da7873bc4);
    start = now_ns();
    measure("pulseperiods-7-level-9", 64, start, pulseperiods(7, 9), 0xf5b5a1f2bf022c6f);
    start = now_ns();
    measure("pulseperiods-7-level-14", 64, start, pulseperiods(7, 14), 0x75e7eb41ca616f49);
    start = now_ns();
    measure("pulseperiods-13-level-2", 64, start, pulseperiods(13, 2), 0x9483df46ddcd142e);
    start = now_ns();
    measure("pulseperiods-13-level-5", 64, start, pulseperiods(13, 5), 0x185db844fe0d597e);
    start = now_ns();
    measure("pulseperiods-13-level-9", 64, start, pulseperiods(13, 9), 0x3ed4efacac8e228d);
    start = now_ns();
    measure("pulseperiods-13-level-14", 64, start, pulseperiods(13, 14), 0x3a7e828b2946869c);
    start = now_ns();
    measure("pulseperiods-20-level-2", 64, start, pulseperiods(20, 2), 0xbbc0d172adf49566);
    start = now_ns();
    measure("pulseperiods-20-level-5", 64, start, pulseperiods(20, 5), 0xd285cbf799fd30b2);
    start = now_ns();
    measure("pulseperiods-20-level-9", 64, start, pulseperiods(20, 9), 0x7ebe5fe8bea0cd27);
    start = now_ns();
    measure("pulseperiods-20-level-14", 64, start, pulseperiods(20, 14), 0x454a50bf0a0328f6);
    start = now_ns();
    measure("pulseperiods-32-level-2", 64, start, pulseperiods(32, 2), 0xb2eeb07d76843df7);
    start = now_ns();
    measure("pulseperiods-32-level-5", 64, start, pulseperiods(32, 5), 0x1bac0c93a70a5921);
    start = now_ns();
    measure("pulseperiods-32-level-9", 64, start, pulseperiods(32, 9), 0x4fb27a5cad366ac9);
    start = now_ns();
    measure("pulseperiods-32-level-14", 64, start, pulseperiods(32, 14), 0x503a5084e49c1482);
}
