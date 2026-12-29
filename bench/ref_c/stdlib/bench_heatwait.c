#define _POSIX_C_SOURCE 200809L
#include "heatwait.h"
#include "../timer.h"

static uint64_t heatwait(unsigned n, unsigned levels) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = heatwait_sample(h, i, n, levels);
    return h;
}

void bench_heatwait(void) {
    uint64_t start;
    start = now_ns();
    measure("heatwait-9-levels-2", 64, start, heatwait(9, 2), 0xf0bdb0447cb0e465);
    start = now_ns();
    measure("heatwait-9-levels-5", 64, start, heatwait(9, 5), 0x6cd9b20eb66a7732);
    start = now_ns();
    measure("heatwait-9-levels-9", 64, start, heatwait(9, 9), 0x24601afa8bdea7fc);
    start = now_ns();
    measure("heatwait-9-levels-16", 64, start, heatwait(9, 16), 0x1abfeb05569a47d1);
    start = now_ns();
    measure("heatwait-17-levels-2", 64, start, heatwait(17, 2), 0xc6ee8c951a628b0d);
    start = now_ns();
    measure("heatwait-17-levels-5", 64, start, heatwait(17, 5), 0xa608b8ea5110f199);
    start = now_ns();
    measure("heatwait-17-levels-9", 64, start, heatwait(17, 9), 0x49826628ed38ebe2);
    start = now_ns();
    measure("heatwait-17-levels-16", 64, start, heatwait(17, 16), 0x779eaa24505e853b);
    start = now_ns();
    measure("heatwait-35-levels-2", 64, start, heatwait(35, 2), 0x3e16805ccbe13c6e);
    start = now_ns();
    measure("heatwait-35-levels-5", 64, start, heatwait(35, 5), 0xcf2e23f9e4efbce7);
    start = now_ns();
    measure("heatwait-35-levels-9", 64, start, heatwait(35, 9), 0xb27dbea88c77a890);
    start = now_ns();
    measure("heatwait-35-levels-16", 64, start, heatwait(35, 16), 0xe4917b184ca77628);
    start = now_ns();
    measure("heatwait-64-levels-2", 64, start, heatwait(64, 2), 0xffad1dc8ba58080c);
    start = now_ns();
    measure("heatwait-64-levels-5", 64, start, heatwait(64, 5), 0x16d37e216fabb103);
    start = now_ns();
    measure("heatwait-64-levels-9", 64, start, heatwait(64, 9), 0x6ec0bbbb2966ce08);
    start = now_ns();
    measure("heatwait-64-levels-16", 64, start, heatwait(64, 16), 0x3833ece3a546fb34);
}
