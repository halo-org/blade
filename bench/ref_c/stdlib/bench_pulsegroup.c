#define _POSIX_C_SOURCE 200809L
#include "pulsegroup.h"
#include "../timer.h"

static uint64_t pulsegroup(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsegroup_sample(h, i, n, level);
    return h;
}

void bench_pulsegroup(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsegroup-7-level-2", 64, start, pulsegroup(7, 2), 0x039e9c523cede020);
    start = now_ns();
    measure("pulsegroup-7-level-5", 64, start, pulsegroup(7, 5), 0x73ca30b28451edf9);
    start = now_ns();
    measure("pulsegroup-7-level-9", 64, start, pulsegroup(7, 9), 0x58bd4f98e72c37ea);
    start = now_ns();
    measure("pulsegroup-7-level-14", 64, start, pulsegroup(7, 14), 0xafd9b2a67b729bcc);
    start = now_ns();
    measure("pulsegroup-13-level-2", 64, start, pulsegroup(13, 2), 0x852c61ac1a0cbd35);
    start = now_ns();
    measure("pulsegroup-13-level-5", 64, start, pulsegroup(13, 5), 0x57cf339855b72b7c);
    start = now_ns();
    measure("pulsegroup-13-level-9", 64, start, pulsegroup(13, 9), 0x1f872887137d069f);
    start = now_ns();
    measure("pulsegroup-13-level-14", 64, start, pulsegroup(13, 14), 0xa810cc7b92b47482);
    start = now_ns();
    measure("pulsegroup-20-level-2", 64, start, pulsegroup(20, 2), 0xf279d99cf31b1ad6);
    start = now_ns();
    measure("pulsegroup-20-level-5", 64, start, pulsegroup(20, 5), 0x81aee57a169f35fa);
    start = now_ns();
    measure("pulsegroup-20-level-9", 64, start, pulsegroup(20, 9), 0x9491d3fdd98b449f);
    start = now_ns();
    measure("pulsegroup-20-level-14", 64, start, pulsegroup(20, 14), 0x795f14f420358599);
    start = now_ns();
    measure("pulsegroup-32-level-2", 64, start, pulsegroup(32, 2), 0x032263102a267ce6);
    start = now_ns();
    measure("pulsegroup-32-level-5", 64, start, pulsegroup(32, 5), 0x9505956fe3a44695);
    start = now_ns();
    measure("pulsegroup-32-level-9", 64, start, pulsegroup(32, 9), 0x7de4dcd8f7113fc1);
    start = now_ns();
    measure("pulsegroup-32-level-14", 64, start, pulsegroup(32, 14), 0xe8e66ad921a5faeb);
}
