#define _POSIX_C_SOURCE 200809L
#include "pulsesource.h"
#include "../timer.h"

static uint64_t pulsesource(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsesource_sample(h, i, n, level);
    return h;
}

void bench_pulsesource(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsesource-7-level-2", 64, start, pulsesource(7, 2), 0x0835f922441947b7);
    start = now_ns();
    measure("pulsesource-7-level-5", 64, start, pulsesource(7, 5), 0x82550902698ffeac);
    start = now_ns();
    measure("pulsesource-7-level-9", 64, start, pulsesource(7, 9), 0xa9900d0152415161);
    start = now_ns();
    measure("pulsesource-7-level-14", 64, start, pulsesource(7, 14), 0x4235cb620c2b986c);
    start = now_ns();
    measure("pulsesource-13-level-2", 64, start, pulsesource(13, 2), 0x9d2eb7f2b15c78b4);
    start = now_ns();
    measure("pulsesource-13-level-5", 64, start, pulsesource(13, 5), 0x00287acc524e02ed);
    start = now_ns();
    measure("pulsesource-13-level-9", 64, start, pulsesource(13, 9), 0xb5848e8f5c8deaf9);
    start = now_ns();
    measure("pulsesource-13-level-14", 64, start, pulsesource(13, 14), 0xcbb0d9948b4dc8c6);
    start = now_ns();
    measure("pulsesource-20-level-2", 64, start, pulsesource(20, 2), 0xf0e908b261361602);
    start = now_ns();
    measure("pulsesource-20-level-5", 64, start, pulsesource(20, 5), 0x484ff255522a02b2);
    start = now_ns();
    measure("pulsesource-20-level-9", 64, start, pulsesource(20, 9), 0x7db9623fd9e9be52);
    start = now_ns();
    measure("pulsesource-20-level-14", 64, start, pulsesource(20, 14), 0x88f107568d4a67a3);
    start = now_ns();
    measure("pulsesource-32-level-2", 64, start, pulsesource(32, 2), 0xfaa09c015da2456e);
    start = now_ns();
    measure("pulsesource-32-level-5", 64, start, pulsesource(32, 5), 0xdc1f08f5f196961b);
    start = now_ns();
    measure("pulsesource-32-level-9", 64, start, pulsesource(32, 9), 0xb3a50d034b6be43f);
    start = now_ns();
    measure("pulsesource-32-level-14", 64, start, pulsesource(32, 14), 0xe1b8724715a31683);
}
