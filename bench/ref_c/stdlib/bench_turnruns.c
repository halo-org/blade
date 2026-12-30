#define _POSIX_C_SOURCE 200809L
#include "turnruns.h"
#include "../timer.h"

static uint64_t turnruns(unsigned n, unsigned levels) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = turnruns_sample(h, i, n, levels);
    return h;
}

void bench_turnruns(void) {
    uint64_t start;
    start = now_ns();
    measure("turnruns-3-levels-1", 64, start, turnruns(3, 1), 0x6282785041e79a01);
    start = now_ns();
    measure("turnruns-3-levels-2", 64, start, turnruns(3, 2), 0x8316d14fb1e488a5);
    start = now_ns();
    measure("turnruns-3-levels-6", 64, start, turnruns(3, 6), 0xb0019f4d1d7feafa);
    start = now_ns();
    measure("turnruns-3-levels-32", 64, start, turnruns(3, 32), 0x2b5b53fd34c92786);
    start = now_ns();
    measure("turnruns-7-levels-1", 64, start, turnruns(7, 1), 0xd806fc389f3c8201);
    start = now_ns();
    measure("turnruns-7-levels-2", 64, start, turnruns(7, 2), 0xa6f2c21a1ae42039);
    start = now_ns();
    measure("turnruns-7-levels-6", 64, start, turnruns(7, 6), 0x277e5103f01c2202);
    start = now_ns();
    measure("turnruns-7-levels-32", 64, start, turnruns(7, 32), 0xff90634601707254);
    start = now_ns();
    measure("turnruns-10-levels-1", 64, start, turnruns(10, 1), 0x1e6e5d4af613fd41);
    start = now_ns();
    measure("turnruns-10-levels-2", 64, start, turnruns(10, 2), 0x0c27738056093c83);
    start = now_ns();
    measure("turnruns-10-levels-6", 64, start, turnruns(10, 6), 0x113b11dcdbd4c9e5);
    start = now_ns();
    measure("turnruns-10-levels-32", 64, start, turnruns(10, 32), 0xb0d1b253b5b71af6);
    start = now_ns();
    measure("turnruns-13-levels-1", 64, start, turnruns(13, 1), 0x72952d9bc16d8e01);
    start = now_ns();
    measure("turnruns-13-levels-2", 64, start, turnruns(13, 2), 0x33b85ef90ff8462f);
    start = now_ns();
    measure("turnruns-13-levels-6", 64, start, turnruns(13, 6), 0x7dffb7bdd182a7ad);
    start = now_ns();
    measure("turnruns-13-levels-32", 64, start, turnruns(13, 32), 0x94e25f1ad9604d16);
}
