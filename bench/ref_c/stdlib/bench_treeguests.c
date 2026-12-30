#define _POSIX_C_SOURCE 200809L
#include "treeguests.h"
#include "../timer.h"

static uint64_t treeguests(unsigned n, unsigned span) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = treeguests_sample(h, i, n, span);
    return h;
}

void bench_treeguests(void) {
    uint64_t start;
    start = now_ns();
    measure("treeguests-6-span-1", 64, start, treeguests(6, 1), 0xe7a0185b8ab1ebdb);
    start = now_ns();
    measure("treeguests-6-span-2", 64, start, treeguests(6, 2), 0xeff7390fc2942ca8);
    start = now_ns();
    measure("treeguests-6-span-4", 64, start, treeguests(6, 4), 0x360e162307c90990);
    start = now_ns();
    measure("treeguests-6-span-14", 64, start, treeguests(6, 14), 0x3eac490be45bce3f);
    start = now_ns();
    measure("treeguests-9-span-1", 64, start, treeguests(9, 1), 0xc99bef94a90475cc);
    start = now_ns();
    measure("treeguests-9-span-2", 64, start, treeguests(9, 2), 0x0182da7ec5b21103);
    start = now_ns();
    measure("treeguests-9-span-4", 64, start, treeguests(9, 4), 0x67535220c6d31db2);
    start = now_ns();
    measure("treeguests-9-span-14", 64, start, treeguests(9, 14), 0x25c5f0c0f7c277f2);
    start = now_ns();
    measure("treeguests-11-span-1", 64, start, treeguests(11, 1), 0x56afcd0e53af7c93);
    start = now_ns();
    measure("treeguests-11-span-2", 64, start, treeguests(11, 2), 0x18dcdcc3f76ac580);
    start = now_ns();
    measure("treeguests-11-span-4", 64, start, treeguests(11, 4), 0xb00c34f2a548972d);
    start = now_ns();
    measure("treeguests-11-span-14", 64, start, treeguests(11, 14), 0x2f59590f5bf26b87);
    start = now_ns();
    measure("treeguests-14-span-1", 64, start, treeguests(14, 1), 0xaf045eec4659f137);
    start = now_ns();
    measure("treeguests-14-span-2", 64, start, treeguests(14, 2), 0x6d62fed2deab70df);
    start = now_ns();
    measure("treeguests-14-span-4", 64, start, treeguests(14, 4), 0xec3709c818698328);
    start = now_ns();
    measure("treeguests-14-span-14", 64, start, treeguests(14, 14), 0x111c2ebfbb7527a4);
}
