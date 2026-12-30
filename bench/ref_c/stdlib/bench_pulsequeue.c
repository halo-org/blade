#define _POSIX_C_SOURCE 200809L
#include "pulsequeue.h"
#include "../timer.h"

static uint64_t pulsequeue(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsequeue_sample(h, i, n, level);
    return h;
}

void bench_pulsequeue(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsequeue-7-level-2", 64, start, pulsequeue(7, 2), 0xaf69cdb045d4858e);
    start = now_ns();
    measure("pulsequeue-7-level-5", 64, start, pulsequeue(7, 5), 0x4d848221291085fd);
    start = now_ns();
    measure("pulsequeue-7-level-9", 64, start, pulsequeue(7, 9), 0x77510feacd8f2eab);
    start = now_ns();
    measure("pulsequeue-7-level-14", 64, start, pulsequeue(7, 14), 0x3abcf0e0f497c6ba);
    start = now_ns();
    measure("pulsequeue-13-level-2", 64, start, pulsequeue(13, 2), 0x57162f91092a60db);
    start = now_ns();
    measure("pulsequeue-13-level-5", 64, start, pulsequeue(13, 5), 0xe4858502ff4576e9);
    start = now_ns();
    measure("pulsequeue-13-level-9", 64, start, pulsequeue(13, 9), 0xeafa4f8b52d6af33);
    start = now_ns();
    measure("pulsequeue-13-level-14", 64, start, pulsequeue(13, 14), 0x290014b3dee35f6d);
    start = now_ns();
    measure("pulsequeue-20-level-2", 64, start, pulsequeue(20, 2), 0xa886c81791b85ece);
    start = now_ns();
    measure("pulsequeue-20-level-5", 64, start, pulsequeue(20, 5), 0xa9bc00e55b54005c);
    start = now_ns();
    measure("pulsequeue-20-level-9", 64, start, pulsequeue(20, 9), 0x8c4ac5b335f6c3b9);
    start = now_ns();
    measure("pulsequeue-20-level-14", 64, start, pulsequeue(20, 14), 0xe34cbed4ae81b1ea);
    start = now_ns();
    measure("pulsequeue-32-level-2", 64, start, pulsequeue(32, 2), 0xd440fc24ccb88370);
    start = now_ns();
    measure("pulsequeue-32-level-5", 64, start, pulsequeue(32, 5), 0xcf56001a4807e712);
    start = now_ns();
    measure("pulsequeue-32-level-9", 64, start, pulsequeue(32, 9), 0xd273282af2eb7aac);
    start = now_ns();
    measure("pulsequeue-32-level-14", 64, start, pulsequeue(32, 14), 0x378cc7b1865dbff8);
}
