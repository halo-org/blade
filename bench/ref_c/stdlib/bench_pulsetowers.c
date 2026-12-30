#define _POSIX_C_SOURCE 200809L
#include "pulsetowers.h"
#include "../timer.h"

static uint64_t pulsetowers(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsetowers_sample(h, i, n, level);
    return h;
}

void bench_pulsetowers(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsetowers-6-level-1", 64, start, pulsetowers(6, 1), 0xb076164039cb2917);
    start = now_ns();
    measure("pulsetowers-6-level-4", 64, start, pulsetowers(6, 4), 0x318cf1c3599360b3);
    start = now_ns();
    measure("pulsetowers-6-level-10", 64, start, pulsetowers(6, 10), 0x155e0a48929ce933);
    start = now_ns();
    measure("pulsetowers-6-level-15", 64, start, pulsetowers(6, 15), 0x98fcadc7de28831a);
    start = now_ns();
    measure("pulsetowers-11-level-1", 64, start, pulsetowers(11, 1), 0x4e9ef61154f174be);
    start = now_ns();
    measure("pulsetowers-11-level-4", 64, start, pulsetowers(11, 4), 0xd53366805afeca9c);
    start = now_ns();
    measure("pulsetowers-11-level-10", 64, start, pulsetowers(11, 10), 0xb9c78ebd6cc431b9);
    start = now_ns();
    measure("pulsetowers-11-level-15", 64, start, pulsetowers(11, 15), 0x85da4f56ba86f913);
    start = now_ns();
    measure("pulsetowers-19-level-1", 64, start, pulsetowers(19, 1), 0x1042ad70c1f77630);
    start = now_ns();
    measure("pulsetowers-19-level-4", 64, start, pulsetowers(19, 4), 0x08b388cfaba0f663);
    start = now_ns();
    measure("pulsetowers-19-level-10", 64, start, pulsetowers(19, 10), 0x72f78c232239c25f);
    start = now_ns();
    measure("pulsetowers-19-level-15", 64, start, pulsetowers(19, 15), 0x22227282c8448080);
    start = now_ns();
    measure("pulsetowers-32-level-1", 64, start, pulsetowers(32, 1), 0x28b260c8442f1ccd);
    start = now_ns();
    measure("pulsetowers-32-level-4", 64, start, pulsetowers(32, 4), 0x2b2aedc3e169b253);
    start = now_ns();
    measure("pulsetowers-32-level-10", 64, start, pulsetowers(32, 10), 0xabe774038b5be984);
    start = now_ns();
    measure("pulsetowers-32-level-15", 64, start, pulsetowers(32, 15), 0xed7e2a054f0cf56c);
}
