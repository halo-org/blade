#define _POSIX_C_SOURCE 200809L
#include "pulseindex.h"
#include "../timer.h"

static uint64_t pulseindex(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulseindex_sample(h, i, n, level);
    return h;
}

void bench_pulseindex(void) {
    uint64_t start;
    start = now_ns();
    measure("pulseindex-7-level-2", 64, start, pulseindex(7, 2), 0x431d18f0b67ed598);
    start = now_ns();
    measure("pulseindex-7-level-5", 64, start, pulseindex(7, 5), 0x2cbc6d8fa4374df7);
    start = now_ns();
    measure("pulseindex-7-level-9", 64, start, pulseindex(7, 9), 0xc522acf08d335f3c);
    start = now_ns();
    measure("pulseindex-7-level-14", 64, start, pulseindex(7, 14), 0x512718b4e0647bcf);
    start = now_ns();
    measure("pulseindex-13-level-2", 64, start, pulseindex(13, 2), 0xeed18455a0cdc167);
    start = now_ns();
    measure("pulseindex-13-level-5", 64, start, pulseindex(13, 5), 0xf21b9a5d45d041a6);
    start = now_ns();
    measure("pulseindex-13-level-9", 64, start, pulseindex(13, 9), 0xb835cb4136596af0);
    start = now_ns();
    measure("pulseindex-13-level-14", 64, start, pulseindex(13, 14), 0x3c53491375abf8a2);
    start = now_ns();
    measure("pulseindex-20-level-2", 64, start, pulseindex(20, 2), 0x35a95609d8a66f7e);
    start = now_ns();
    measure("pulseindex-20-level-5", 64, start, pulseindex(20, 5), 0x53263e899c1050dc);
    start = now_ns();
    measure("pulseindex-20-level-9", 64, start, pulseindex(20, 9), 0xb48fe7a8da6eea3b);
    start = now_ns();
    measure("pulseindex-20-level-14", 64, start, pulseindex(20, 14), 0x410988ea39d20bed);
    start = now_ns();
    measure("pulseindex-32-level-2", 64, start, pulseindex(32, 2), 0x8a43f705cb6ca570);
    start = now_ns();
    measure("pulseindex-32-level-5", 64, start, pulseindex(32, 5), 0x7103842121dfaab7);
    start = now_ns();
    measure("pulseindex-32-level-9", 64, start, pulseindex(32, 9), 0xad539581336df063);
    start = now_ns();
    measure("pulseindex-32-level-14", 64, start, pulseindex(32, 14), 0x2e3834eec04f60bb);
}
