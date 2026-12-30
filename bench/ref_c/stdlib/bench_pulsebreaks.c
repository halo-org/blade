#define _POSIX_C_SOURCE 200809L
#include "pulsebreaks.h"
#include "../timer.h"

static uint64_t pulsebreaks(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsebreaks_sample(h, i, n, level);
    return h;
}

void bench_pulsebreaks(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsebreaks-7-level-2", 64, start, pulsebreaks(7, 2), 0x18f7cc572d16add5);
    start = now_ns();
    measure("pulsebreaks-7-level-5", 64, start, pulsebreaks(7, 5), 0xc370cd99b8f2113f);
    start = now_ns();
    measure("pulsebreaks-7-level-9", 64, start, pulsebreaks(7, 9), 0x6785de4e4a7ce0cd);
    start = now_ns();
    measure("pulsebreaks-7-level-14", 64, start, pulsebreaks(7, 14), 0xcdb0cf0116a8b1eb);
    start = now_ns();
    measure("pulsebreaks-13-level-2", 64, start, pulsebreaks(13, 2), 0x82140ee343042661);
    start = now_ns();
    measure("pulsebreaks-13-level-5", 64, start, pulsebreaks(13, 5), 0x7a4079cab07eb26b);
    start = now_ns();
    measure("pulsebreaks-13-level-9", 64, start, pulsebreaks(13, 9), 0x5781492e0179971c);
    start = now_ns();
    measure("pulsebreaks-13-level-14", 64, start, pulsebreaks(13, 14), 0x97446f7d1de1435b);
    start = now_ns();
    measure("pulsebreaks-20-level-2", 64, start, pulsebreaks(20, 2), 0x92b7399260d52012);
    start = now_ns();
    measure("pulsebreaks-20-level-5", 64, start, pulsebreaks(20, 5), 0x49bb88af979fb6e2);
    start = now_ns();
    measure("pulsebreaks-20-level-9", 64, start, pulsebreaks(20, 9), 0x4c069b1db8238296);
    start = now_ns();
    measure("pulsebreaks-20-level-14", 64, start, pulsebreaks(20, 14), 0x7592392d089cce16);
    start = now_ns();
    measure("pulsebreaks-32-level-2", 64, start, pulsebreaks(32, 2), 0x125be24a42cfb855);
    start = now_ns();
    measure("pulsebreaks-32-level-5", 64, start, pulsebreaks(32, 5), 0xbbe0986e27d793fd);
    start = now_ns();
    measure("pulsebreaks-32-level-9", 64, start, pulsebreaks(32, 9), 0x844f49c3e901633c);
    start = now_ns();
    measure("pulsebreaks-32-level-14", 64, start, pulsebreaks(32, 14), 0x7a7cf6ce241faaf2);
}
