#define _POSIX_C_SOURCE 200809L
#include "coinmiss.h"
#include "../timer.h"

static uint64_t coinmiss(unsigned n, unsigned limit) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = coinmiss_sample(h, i, n, limit);
    return h;
}

void bench_coinmiss(void) {
    uint64_t start;
    start = now_ns();
    measure("coinmiss-4-limit-2", 64, start, coinmiss(4, 2), 0x04869495e4bbca15);
    start = now_ns();
    measure("coinmiss-4-limit-5", 64, start, coinmiss(4, 5), 0xec722e46c4c72129);
    start = now_ns();
    measure("coinmiss-4-limit-13", 64, start, coinmiss(4, 13), 0x317f89e365108e49);
    start = now_ns();
    measure("coinmiss-4-limit-29", 64, start, coinmiss(4, 29), 0x01ffa70e8bb50927);
    start = now_ns();
    measure("coinmiss-9-limit-2", 64, start, coinmiss(9, 2), 0xe8a17a060fcf2301);
    start = now_ns();
    measure("coinmiss-9-limit-5", 64, start, coinmiss(9, 5), 0x843df996326d4315);
    start = now_ns();
    measure("coinmiss-9-limit-13", 64, start, coinmiss(9, 13), 0x6a90cc110f77f6ff);
    start = now_ns();
    measure("coinmiss-9-limit-29", 64, start, coinmiss(9, 29), 0xd7f07f47ff82c644);
    start = now_ns();
    measure("coinmiss-17-limit-2", 64, start, coinmiss(17, 2), 0x9bb4f31cf8001ddb);
    start = now_ns();
    measure("coinmiss-17-limit-5", 64, start, coinmiss(17, 5), 0x5311d35bb15c5410);
    start = now_ns();
    measure("coinmiss-17-limit-13", 64, start, coinmiss(17, 13), 0xba1d3600f7a645c5);
    start = now_ns();
    measure("coinmiss-17-limit-29", 64, start, coinmiss(17, 29), 0xb87da9bc07585726);
    start = now_ns();
    measure("coinmiss-32-limit-2", 64, start, coinmiss(32, 2), 0x1abafa4d4530c0dd);
    start = now_ns();
    measure("coinmiss-32-limit-5", 64, start, coinmiss(32, 5), 0xf5e83138949d226d);
    start = now_ns();
    measure("coinmiss-32-limit-13", 64, start, coinmiss(32, 13), 0x403197e4f8da410c);
    start = now_ns();
    measure("coinmiss-32-limit-29", 64, start, coinmiss(32, 29), 0x5ac487f8f821e3da);
}
