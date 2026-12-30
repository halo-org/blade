#define _POSIX_C_SOURCE 200809L
#include "pulsebalance.h"
#include "../timer.h"

static uint64_t pulsebalance(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsebalance_sample(h, i, n, level);
    return h;
}

void bench_pulsebalance(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsebalance-7-level-2", 64, start, pulsebalance(7, 2), 0x01f2f441747005db);
    start = now_ns();
    measure("pulsebalance-7-level-5", 64, start, pulsebalance(7, 5), 0xb3f7009dba56c278);
    start = now_ns();
    measure("pulsebalance-7-level-9", 64, start, pulsebalance(7, 9), 0xc0a4cc81f79c76da);
    start = now_ns();
    measure("pulsebalance-7-level-14", 64, start, pulsebalance(7, 14), 0x3ba9dcaee7fc1581);
    start = now_ns();
    measure("pulsebalance-13-level-2", 64, start, pulsebalance(13, 2), 0xc357cef6373d0ec9);
    start = now_ns();
    measure("pulsebalance-13-level-5", 64, start, pulsebalance(13, 5), 0x2a2084ccabe43cdb);
    start = now_ns();
    measure("pulsebalance-13-level-9", 64, start, pulsebalance(13, 9), 0x74116510b9a20c8f);
    start = now_ns();
    measure("pulsebalance-13-level-14", 64, start, pulsebalance(13, 14), 0xb85c5100522697e5);
    start = now_ns();
    measure("pulsebalance-20-level-2", 64, start, pulsebalance(20, 2), 0x746bacda52b3267c);
    start = now_ns();
    measure("pulsebalance-20-level-5", 64, start, pulsebalance(20, 5), 0xc75af6e6915f6a1e);
    start = now_ns();
    measure("pulsebalance-20-level-9", 64, start, pulsebalance(20, 9), 0xe804bf63344a6112);
    start = now_ns();
    measure("pulsebalance-20-level-14", 64, start, pulsebalance(20, 14), 0xdaf5587f85507fc5);
    start = now_ns();
    measure("pulsebalance-32-level-2", 64, start, pulsebalance(32, 2), 0xf0f1fcd8f3a07e54);
    start = now_ns();
    measure("pulsebalance-32-level-5", 64, start, pulsebalance(32, 5), 0xa7c353facd9539df);
    start = now_ns();
    measure("pulsebalance-32-level-9", 64, start, pulsebalance(32, 9), 0xef74e522b43c8dc1);
    start = now_ns();
    measure("pulsebalance-32-level-14", 64, start, pulsebalance(32, 14), 0x279b97da1e845370);
}
