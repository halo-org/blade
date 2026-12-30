#define _POSIX_C_SOURCE 200809L
#include "rankwait.h"
#include "../timer.h"

static uint64_t rankwait(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = rankwait_sample(h, i, n, reach);
    return h;
}

void bench_rankwait(void) {
    uint64_t start;
    start = now_ns();
    measure("rankwait-8-reach-4", 64, start, rankwait(8, 4), 0x3b157488a2c3d67d);
    start = now_ns();
    measure("rankwait-8-reach-5", 64, start, rankwait(8, 5), 0x706115de4c967701);
    start = now_ns();
    measure("rankwait-8-reach-6", 64, start, rankwait(8, 6), 0x4d72677e3a1b17cb);
    start = now_ns();
    measure("rankwait-8-reach-8", 64, start, rankwait(8, 8), 0x535b40b20fb6958f);
    start = now_ns();
    measure("rankwait-13-reach-4", 64, start, rankwait(13, 4), 0x172877e5244d2430);
    start = now_ns();
    measure("rankwait-13-reach-5", 64, start, rankwait(13, 5), 0xa31fd1d2dda6f6cd);
    start = now_ns();
    measure("rankwait-13-reach-6", 64, start, rankwait(13, 6), 0x290207c34919686f);
    start = now_ns();
    measure("rankwait-13-reach-8", 64, start, rankwait(13, 8), 0xddb83d82a01f251b);
    start = now_ns();
    measure("rankwait-21-reach-4", 64, start, rankwait(21, 4), 0x40dbe8f61315e99f);
    start = now_ns();
    measure("rankwait-21-reach-5", 64, start, rankwait(21, 5), 0x5429639a00a67574);
    start = now_ns();
    measure("rankwait-21-reach-6", 64, start, rankwait(21, 6), 0x93536738f4ddc7b6);
    start = now_ns();
    measure("rankwait-21-reach-8", 64, start, rankwait(21, 8), 0xfcdb3d7704a556ca);
    start = now_ns();
    measure("rankwait-32-reach-4", 64, start, rankwait(32, 4), 0x9bf4c58943847844);
    start = now_ns();
    measure("rankwait-32-reach-5", 64, start, rankwait(32, 5), 0xf64724381a39c3f6);
    start = now_ns();
    measure("rankwait-32-reach-6", 64, start, rankwait(32, 6), 0x22ae25e3b0d50876);
    start = now_ns();
    measure("rankwait-32-reach-8", 64, start, rankwait(32, 8), 0xd9da58140fb9f837);
}
