#define _POSIX_C_SOURCE 200809L
#include "rankleaps.h"
#include "../timer.h"

static uint64_t rankleaps(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = rankleaps_sample(h, i, n, reach);
    return h;
}

void bench_rankleaps(void) {
    uint64_t start;
    start = now_ns();
    measure("rankleaps-8-reach-4", 64, start, rankleaps(8, 4), 0xec7334f6b887cfb2);
    start = now_ns();
    measure("rankleaps-8-reach-5", 64, start, rankleaps(8, 5), 0x8d9e5d5b93a4bd2a);
    start = now_ns();
    measure("rankleaps-8-reach-6", 64, start, rankleaps(8, 6), 0xbdd7e34bfd9896c2);
    start = now_ns();
    measure("rankleaps-8-reach-8", 64, start, rankleaps(8, 8), 0x47dc350f405af366);
    start = now_ns();
    measure("rankleaps-13-reach-4", 64, start, rankleaps(13, 4), 0x35f9c3bb6bead43c);
    start = now_ns();
    measure("rankleaps-13-reach-5", 64, start, rankleaps(13, 5), 0x4db828c092e32053);
    start = now_ns();
    measure("rankleaps-13-reach-6", 64, start, rankleaps(13, 6), 0x05630abd9d95617d);
    start = now_ns();
    measure("rankleaps-13-reach-8", 64, start, rankleaps(13, 8), 0xe5c3ba1d31c5ed63);
    start = now_ns();
    measure("rankleaps-21-reach-4", 64, start, rankleaps(21, 4), 0xe059c2a8de77c2bf);
    start = now_ns();
    measure("rankleaps-21-reach-5", 64, start, rankleaps(21, 5), 0x39a31d5184822893);
    start = now_ns();
    measure("rankleaps-21-reach-6", 64, start, rankleaps(21, 6), 0x39dd13201588494e);
    start = now_ns();
    measure("rankleaps-21-reach-8", 64, start, rankleaps(21, 8), 0x1b195f7ac9712b49);
    start = now_ns();
    measure("rankleaps-32-reach-4", 64, start, rankleaps(32, 4), 0x44627b999ba3c230);
    start = now_ns();
    measure("rankleaps-32-reach-5", 64, start, rankleaps(32, 5), 0x3bf1d29d021f0bb3);
    start = now_ns();
    measure("rankleaps-32-reach-6", 64, start, rankleaps(32, 6), 0x81c9906b28483b7f);
    start = now_ns();
    measure("rankleaps-32-reach-8", 64, start, rankleaps(32, 8), 0x4763d376c1d97ad6);
}
