#define _POSIX_C_SOURCE 200809L
#include "treecover.h"
#include "../timer.h"

static uint64_t treecover(unsigned n, unsigned span) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = treecover_sample(h, i, n, span);
    return h;
}

void bench_treecover(void) {
    uint64_t start;
    start = now_ns();
    measure("treecover-6-span-2", 64, start, treecover(6, 2), 0xf2a9838061a7090e);
    start = now_ns();
    measure("treecover-6-span-3", 64, start, treecover(6, 3), 0xf7243d3ed31c01ec);
    start = now_ns();
    measure("treecover-6-span-4", 64, start, treecover(6, 4), 0x7e12b691e5bcd49d);
    start = now_ns();
    measure("treecover-6-span-14", 64, start, treecover(6, 14), 0x7b421ff153ae5e1e);
    start = now_ns();
    measure("treecover-8-span-2", 64, start, treecover(8, 2), 0x4890aed216e11f79);
    start = now_ns();
    measure("treecover-8-span-3", 64, start, treecover(8, 3), 0x670df5c9af1a98c4);
    start = now_ns();
    measure("treecover-8-span-4", 64, start, treecover(8, 4), 0x75c597b738973ad5);
    start = now_ns();
    measure("treecover-8-span-14", 64, start, treecover(8, 14), 0xfb7343d4b7713ab0);
    start = now_ns();
    measure("treecover-11-span-2", 64, start, treecover(11, 2), 0x935372f541fcc9ad);
    start = now_ns();
    measure("treecover-11-span-3", 64, start, treecover(11, 3), 0x5e26bf7828ae900d);
    start = now_ns();
    measure("treecover-11-span-4", 64, start, treecover(11, 4), 0xecf99d756caff04a);
    start = now_ns();
    measure("treecover-11-span-14", 64, start, treecover(11, 14), 0xab996d029b9de47f);
    start = now_ns();
    measure("treecover-14-span-2", 64, start, treecover(14, 2), 0x40d0858f3f5bbbae);
    start = now_ns();
    measure("treecover-14-span-3", 64, start, treecover(14, 3), 0x9a77d99f6d793bbf);
    start = now_ns();
    measure("treecover-14-span-4", 64, start, treecover(14, 4), 0xc7b55f0d2679032e);
    start = now_ns();
    measure("treecover-14-span-14", 64, start, treecover(14, 14), 0xceaacf3ed73ce123);
}
