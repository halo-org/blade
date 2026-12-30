#define _POSIX_C_SOURCE 200809L
#include "pulseparts.h"
#include "../timer.h"

static uint64_t pulseparts(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulseparts_sample(h, i, n, level);
    return h;
}

void bench_pulseparts(void) {
    uint64_t start;
    start = now_ns();
    measure("pulseparts-7-level-2", 64, start, pulseparts(7, 2), 0x3489e29ba79d2c5f);
    start = now_ns();
    measure("pulseparts-7-level-5", 64, start, pulseparts(7, 5), 0xf31095bef3394675);
    start = now_ns();
    measure("pulseparts-7-level-9", 64, start, pulseparts(7, 9), 0x15b796d48a2ab99b);
    start = now_ns();
    measure("pulseparts-7-level-14", 64, start, pulseparts(7, 14), 0x92088077fff79d28);
    start = now_ns();
    measure("pulseparts-13-level-2", 64, start, pulseparts(13, 2), 0xde86ec3aebe0c918);
    start = now_ns();
    measure("pulseparts-13-level-5", 64, start, pulseparts(13, 5), 0x768092d6a1aa5b1b);
    start = now_ns();
    measure("pulseparts-13-level-9", 64, start, pulseparts(13, 9), 0x9adbd0cf0c9983ba);
    start = now_ns();
    measure("pulseparts-13-level-14", 64, start, pulseparts(13, 14), 0xc822e28f78910402);
    start = now_ns();
    measure("pulseparts-20-level-2", 64, start, pulseparts(20, 2), 0x3a8271b9809b73fd);
    start = now_ns();
    measure("pulseparts-20-level-5", 64, start, pulseparts(20, 5), 0xecd0b0444e8c8232);
    start = now_ns();
    measure("pulseparts-20-level-9", 64, start, pulseparts(20, 9), 0x05452a0228d62d9f);
    start = now_ns();
    measure("pulseparts-20-level-14", 64, start, pulseparts(20, 14), 0xa8711d95cdbd8bd5);
    start = now_ns();
    measure("pulseparts-32-level-2", 64, start, pulseparts(32, 2), 0x856f7465c92f25eb);
    start = now_ns();
    measure("pulseparts-32-level-5", 64, start, pulseparts(32, 5), 0xb6fcad95a6cf724e);
    start = now_ns();
    measure("pulseparts-32-level-9", 64, start, pulseparts(32, 9), 0x94e4a717cf043bec);
    start = now_ns();
    measure("pulseparts-32-level-14", 64, start, pulseparts(32, 14), 0xea8ec7b6258f8574);
}
