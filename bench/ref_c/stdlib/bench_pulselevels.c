#define _POSIX_C_SOURCE 200809L
#include "pulselevels.h"
#include "../timer.h"

static uint64_t pulselevels(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulselevels_sample(h, i, n, level);
    return h;
}

void bench_pulselevels(void) {
    uint64_t start;
    start = now_ns();
    measure("pulselevels-7-level-2", 64, start, pulselevels(7, 2), 0x00983dbab6d1c346);
    start = now_ns();
    measure("pulselevels-7-level-5", 64, start, pulselevels(7, 5), 0x737b865586b8cf93);
    start = now_ns();
    measure("pulselevels-7-level-9", 64, start, pulselevels(7, 9), 0x680d71b2bc96fffe);
    start = now_ns();
    measure("pulselevels-7-level-14", 64, start, pulselevels(7, 14), 0xc5fdf6ba3529b935);
    start = now_ns();
    measure("pulselevels-13-level-2", 64, start, pulselevels(13, 2), 0x6a970b14e94439e8);
    start = now_ns();
    measure("pulselevels-13-level-5", 64, start, pulselevels(13, 5), 0x96d26cabdacd8b2b);
    start = now_ns();
    measure("pulselevels-13-level-9", 64, start, pulselevels(13, 9), 0x580e266ee5ad08a1);
    start = now_ns();
    measure("pulselevels-13-level-14", 64, start, pulselevels(13, 14), 0x634b222d9b063d69);
    start = now_ns();
    measure("pulselevels-20-level-2", 64, start, pulselevels(20, 2), 0x261d549c73ac62b6);
    start = now_ns();
    measure("pulselevels-20-level-5", 64, start, pulselevels(20, 5), 0x9752fece430430b5);
    start = now_ns();
    measure("pulselevels-20-level-9", 64, start, pulselevels(20, 9), 0x4babdc925e9119a4);
    start = now_ns();
    measure("pulselevels-20-level-14", 64, start, pulselevels(20, 14), 0x00ddff695b6f1a3b);
    start = now_ns();
    measure("pulselevels-32-level-2", 64, start, pulselevels(32, 2), 0xa8eb1c5100dca9df);
    start = now_ns();
    measure("pulselevels-32-level-5", 64, start, pulselevels(32, 5), 0x0c2ce20d7d1f5490);
    start = now_ns();
    measure("pulselevels-32-level-9", 64, start, pulselevels(32, 9), 0xf0290a0f2dfb3ae9);
    start = now_ns();
    measure("pulselevels-32-level-14", 64, start, pulselevels(32, 14), 0xbd9b0ad3990cae6d);
}
