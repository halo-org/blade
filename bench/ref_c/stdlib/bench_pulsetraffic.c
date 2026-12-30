#define _POSIX_C_SOURCE 200809L
#include "pulsetraffic.h"
#include "../timer.h"

static uint64_t pulsetraffic(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsetraffic_sample(h, i, n, level);
    return h;
}

void bench_pulsetraffic(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsetraffic-7-level-2", 64, start, pulsetraffic(7, 2), 0xcbb5e8d0280dfca8);
    start = now_ns();
    measure("pulsetraffic-7-level-5", 64, start, pulsetraffic(7, 5), 0x5fc20da1afdcbeae);
    start = now_ns();
    measure("pulsetraffic-7-level-9", 64, start, pulsetraffic(7, 9), 0x860d2889a6838577);
    start = now_ns();
    measure("pulsetraffic-7-level-14", 64, start, pulsetraffic(7, 14), 0x6e17698918c29708);
    start = now_ns();
    measure("pulsetraffic-13-level-2", 64, start, pulsetraffic(13, 2), 0xfffd11a93958b941);
    start = now_ns();
    measure("pulsetraffic-13-level-5", 64, start, pulsetraffic(13, 5), 0xa247d6c698d19aca);
    start = now_ns();
    measure("pulsetraffic-13-level-9", 64, start, pulsetraffic(13, 9), 0x891dc578ce8413bc);
    start = now_ns();
    measure("pulsetraffic-13-level-14", 64, start, pulsetraffic(13, 14), 0xd38978c44a0997ef);
    start = now_ns();
    measure("pulsetraffic-20-level-2", 64, start, pulsetraffic(20, 2), 0x34b2eb42b765c97b);
    start = now_ns();
    measure("pulsetraffic-20-level-5", 64, start, pulsetraffic(20, 5), 0x79069cd3c09edbbc);
    start = now_ns();
    measure("pulsetraffic-20-level-9", 64, start, pulsetraffic(20, 9), 0x0c8f2bac59d135af);
    start = now_ns();
    measure("pulsetraffic-20-level-14", 64, start, pulsetraffic(20, 14), 0x001374053823626a);
    start = now_ns();
    measure("pulsetraffic-32-level-2", 64, start, pulsetraffic(32, 2), 0x0ccc57d10e606843);
    start = now_ns();
    measure("pulsetraffic-32-level-5", 64, start, pulsetraffic(32, 5), 0x42765798c9a5f038);
    start = now_ns();
    measure("pulsetraffic-32-level-9", 64, start, pulsetraffic(32, 9), 0xe29db2e7e6c32101);
    start = now_ns();
    measure("pulsetraffic-32-level-14", 64, start, pulsetraffic(32, 14), 0x3869447e26e60c4e);
}
