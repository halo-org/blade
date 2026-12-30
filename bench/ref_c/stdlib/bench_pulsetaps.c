#define _POSIX_C_SOURCE 200809L
#include "pulsetaps.h"
#include "../timer.h"

static uint64_t pulsetaps(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsetaps_sample(h, i, n, level);
    return h;
}

void bench_pulsetaps(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsetaps-7-level-2", 64, start, pulsetaps(7, 2), 0xf3f6601d29a14ca0);
    start = now_ns();
    measure("pulsetaps-7-level-5", 64, start, pulsetaps(7, 5), 0x6658dee933a5c94d);
    start = now_ns();
    measure("pulsetaps-7-level-9", 64, start, pulsetaps(7, 9), 0xee4e180bb267b2b2);
    start = now_ns();
    measure("pulsetaps-7-level-14", 64, start, pulsetaps(7, 14), 0xf9c43ea47fa0e644);
    start = now_ns();
    measure("pulsetaps-13-level-2", 64, start, pulsetaps(13, 2), 0x8a44d0ca0cd8eefd);
    start = now_ns();
    measure("pulsetaps-13-level-5", 64, start, pulsetaps(13, 5), 0x3e9b8180270a815c);
    start = now_ns();
    measure("pulsetaps-13-level-9", 64, start, pulsetaps(13, 9), 0x673aa7fe7c2f76c1);
    start = now_ns();
    measure("pulsetaps-13-level-14", 64, start, pulsetaps(13, 14), 0x68d3c675815d3101);
    start = now_ns();
    measure("pulsetaps-20-level-2", 64, start, pulsetaps(20, 2), 0x5d7e19e375517efc);
    start = now_ns();
    measure("pulsetaps-20-level-5", 64, start, pulsetaps(20, 5), 0x3ec2195995b58304);
    start = now_ns();
    measure("pulsetaps-20-level-9", 64, start, pulsetaps(20, 9), 0x1a161e8c05d1f8fe);
    start = now_ns();
    measure("pulsetaps-20-level-14", 64, start, pulsetaps(20, 14), 0x2eb250c3d27b4930);
    start = now_ns();
    measure("pulsetaps-32-level-2", 64, start, pulsetaps(32, 2), 0x60b1213f2c2ba180);
    start = now_ns();
    measure("pulsetaps-32-level-5", 64, start, pulsetaps(32, 5), 0xdb76ccc51a3600e2);
    start = now_ns();
    measure("pulsetaps-32-level-9", 64, start, pulsetaps(32, 9), 0x708534f2c3c95e6d);
    start = now_ns();
    measure("pulsetaps-32-level-14", 64, start, pulsetaps(32, 14), 0x3302bd49518439cd);
}
