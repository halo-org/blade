#define _POSIX_C_SOURCE 200809L
#include "knockout.h"
#include "../timer.h"

static uint64_t knockout(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = knockout_sample(h, i, n, reach);
    return h;
}

void bench_knockout(void) {
    uint64_t start;
    start = now_ns();
    measure("knockout-8-reach-4", 64, start, knockout(8, 4), 0xf238030a864a9447);
    start = now_ns();
    measure("knockout-8-reach-5", 64, start, knockout(8, 5), 0x4a9bc95e2ba64e93);
    start = now_ns();
    measure("knockout-8-reach-6", 64, start, knockout(8, 6), 0x5bd9a98bb0e28eb3);
    start = now_ns();
    measure("knockout-8-reach-8", 64, start, knockout(8, 8), 0x3d23665ac9d9a113);
    start = now_ns();
    measure("knockout-13-reach-4", 64, start, knockout(13, 4), 0x734c9bb06aba0f41);
    start = now_ns();
    measure("knockout-13-reach-5", 64, start, knockout(13, 5), 0x748dc3f287873703);
    start = now_ns();
    measure("knockout-13-reach-6", 64, start, knockout(13, 6), 0x89551592a34a78a9);
    start = now_ns();
    measure("knockout-13-reach-8", 64, start, knockout(13, 8), 0x7d2080a8f2e056c5);
    start = now_ns();
    measure("knockout-21-reach-4", 64, start, knockout(21, 4), 0x6379afc47d36322b);
    start = now_ns();
    measure("knockout-21-reach-5", 64, start, knockout(21, 5), 0xaa41f6bb0654113b);
    start = now_ns();
    measure("knockout-21-reach-6", 64, start, knockout(21, 6), 0xf2b8508316da0eb8);
    start = now_ns();
    measure("knockout-21-reach-8", 64, start, knockout(21, 8), 0x95924a5553e1597e);
    start = now_ns();
    measure("knockout-32-reach-4", 64, start, knockout(32, 4), 0xd0720cbcea366483);
    start = now_ns();
    measure("knockout-32-reach-5", 64, start, knockout(32, 5), 0xbfd108b37abfa7c5);
    start = now_ns();
    measure("knockout-32-reach-6", 64, start, knockout(32, 6), 0x8c5ac73d09ceebd1);
    start = now_ns();
    measure("knockout-32-reach-8", 64, start, knockout(32, 8), 0x9e300cca4e30e63d);
}
