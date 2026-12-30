#define _POSIX_C_SOURCE 200809L
#include "ringpicks.h"
#include "../timer.h"

static uint64_t ringpicks(unsigned n, unsigned levels) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = ringpicks_sample(h, i, n, levels);
    return h;
}

void bench_ringpicks(void) {
    uint64_t start;
    start = now_ns();
    measure("ringpicks-3-levels-2", 64, start, ringpicks(3, 2), 0x96799653e6b79ce7);
    start = now_ns();
    measure("ringpicks-3-levels-5", 64, start, ringpicks(3, 5), 0x2f414b7567037564);
    start = now_ns();
    measure("ringpicks-3-levels-13", 64, start, ringpicks(3, 13), 0xc15f3ef28b568417);
    start = now_ns();
    measure("ringpicks-3-levels-31", 64, start, ringpicks(3, 31), 0x512e31104a559c4c);
    start = now_ns();
    measure("ringpicks-6-levels-2", 64, start, ringpicks(6, 2), 0x51c0f580f2dbd0a4);
    start = now_ns();
    measure("ringpicks-6-levels-5", 64, start, ringpicks(6, 5), 0x78d6d0243a479d79);
    start = now_ns();
    measure("ringpicks-6-levels-13", 64, start, ringpicks(6, 13), 0x17525849b4b347e9);
    start = now_ns();
    measure("ringpicks-6-levels-31", 64, start, ringpicks(6, 31), 0xbfda24a6b84f05c8);
    start = now_ns();
    measure("ringpicks-10-levels-2", 64, start, ringpicks(10, 2), 0x09f071cb1dd75379);
    start = now_ns();
    measure("ringpicks-10-levels-5", 64, start, ringpicks(10, 5), 0x4a76a80af0839d16);
    start = now_ns();
    measure("ringpicks-10-levels-13", 64, start, ringpicks(10, 13), 0x0526dd4efa751ecf);
    start = now_ns();
    measure("ringpicks-10-levels-31", 64, start, ringpicks(10, 31), 0x090fb30dd4647f8c);
    start = now_ns();
    measure("ringpicks-14-levels-2", 64, start, ringpicks(14, 2), 0xbb744579801f232b);
    start = now_ns();
    measure("ringpicks-14-levels-5", 64, start, ringpicks(14, 5), 0x04ab3bfa86105836);
    start = now_ns();
    measure("ringpicks-14-levels-13", 64, start, ringpicks(14, 13), 0x1f1b7db34eae4bcb);
    start = now_ns();
    measure("ringpicks-14-levels-31", 64, start, ringpicks(14, 31), 0x1a13ba6fe95e4957);
}
