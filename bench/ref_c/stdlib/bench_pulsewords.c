#define _POSIX_C_SOURCE 200809L
#include "pulsewords.h"
#include "../timer.h"

static uint64_t pulsewords(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsewords_sample(h, i, n, level);
    return h;
}

void bench_pulsewords(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsewords-7-level-2", 64, start, pulsewords(7, 2), 0x54986e0687eb87d4);
    start = now_ns();
    measure("pulsewords-7-level-5", 64, start, pulsewords(7, 5), 0xb00f068af4ddb0e3);
    start = now_ns();
    measure("pulsewords-7-level-9", 64, start, pulsewords(7, 9), 0x2c698252c2a28b24);
    start = now_ns();
    measure("pulsewords-7-level-14", 64, start, pulsewords(7, 14), 0x049a0a2b4f965852);
    start = now_ns();
    measure("pulsewords-13-level-2", 64, start, pulsewords(13, 2), 0x97b3f63a306867a7);
    start = now_ns();
    measure("pulsewords-13-level-5", 64, start, pulsewords(13, 5), 0x4263cc524bef97fa);
    start = now_ns();
    measure("pulsewords-13-level-9", 64, start, pulsewords(13, 9), 0xf43835e2037a5432);
    start = now_ns();
    measure("pulsewords-13-level-14", 64, start, pulsewords(13, 14), 0x3a24d4a93ef7b897);
    start = now_ns();
    measure("pulsewords-20-level-2", 64, start, pulsewords(20, 2), 0xc1299ddaf623582e);
    start = now_ns();
    measure("pulsewords-20-level-5", 64, start, pulsewords(20, 5), 0xe9cf22267ab56980);
    start = now_ns();
    measure("pulsewords-20-level-9", 64, start, pulsewords(20, 9), 0x651131470a8593c8);
    start = now_ns();
    measure("pulsewords-20-level-14", 64, start, pulsewords(20, 14), 0x27b6ea5859b7249a);
    start = now_ns();
    measure("pulsewords-32-level-2", 64, start, pulsewords(32, 2), 0xd8f66f7dfaad31fe);
    start = now_ns();
    measure("pulsewords-32-level-5", 64, start, pulsewords(32, 5), 0x8d1f8100c5218719);
    start = now_ns();
    measure("pulsewords-32-level-9", 64, start, pulsewords(32, 9), 0x44fedd50496ecaa4);
    start = now_ns();
    measure("pulsewords-32-level-14", 64, start, pulsewords(32, 14), 0x1ba224b165194ed6);
}
