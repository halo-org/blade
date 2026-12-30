#define _POSIX_C_SOURCE 200809L
#include "gapjoins.h"
#include "../timer.h"

static uint64_t gapjoins(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = gapjoins_sample(h, i, n, reach);
    return h;
}

void bench_gapjoins(void) {
    uint64_t start;
    start = now_ns();
    measure("gapjoins-8-reach-4", 64, start, gapjoins(8, 4), 0x3e0735237a5f092d);
    start = now_ns();
    measure("gapjoins-8-reach-5", 64, start, gapjoins(8, 5), 0x4736b354bcd57cdd);
    start = now_ns();
    measure("gapjoins-8-reach-6", 64, start, gapjoins(8, 6), 0xc9d8763145eb988d);
    start = now_ns();
    measure("gapjoins-8-reach-8", 64, start, gapjoins(8, 8), 0x495263994769322d);
    start = now_ns();
    measure("gapjoins-13-reach-4", 64, start, gapjoins(13, 4), 0xf0294adb608644f9);
    start = now_ns();
    measure("gapjoins-13-reach-5", 64, start, gapjoins(13, 5), 0x77ec8c75d31dc46f);
    start = now_ns();
    measure("gapjoins-13-reach-6", 64, start, gapjoins(13, 6), 0x7c21f694281ec499);
    start = now_ns();
    measure("gapjoins-13-reach-8", 64, start, gapjoins(13, 8), 0x03ec2858f1935c9d);
    start = now_ns();
    measure("gapjoins-21-reach-4", 64, start, gapjoins(21, 4), 0xa4014b3d0288208f);
    start = now_ns();
    measure("gapjoins-21-reach-5", 64, start, gapjoins(21, 5), 0x195e3496d0d0d3dd);
    start = now_ns();
    measure("gapjoins-21-reach-6", 64, start, gapjoins(21, 6), 0x9c416d31421f2a9b);
    start = now_ns();
    measure("gapjoins-21-reach-8", 64, start, gapjoins(21, 8), 0x8e4d1628c2cb72bd);
    start = now_ns();
    measure("gapjoins-32-reach-4", 64, start, gapjoins(32, 4), 0x7bddc2013f4be6c9);
    start = now_ns();
    measure("gapjoins-32-reach-5", 64, start, gapjoins(32, 5), 0xba0fc289198c9145);
    start = now_ns();
    measure("gapjoins-32-reach-6", 64, start, gapjoins(32, 6), 0x0cf883ed8f29f67f);
    start = now_ns();
    measure("gapjoins-32-reach-8", 64, start, gapjoins(32, 8), 0x1a50ab41fdce06f9);
}
