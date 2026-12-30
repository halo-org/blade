#define _POSIX_C_SOURCE 200809L
#include "pulsegaps.h"
#include "../timer.h"

static uint64_t pulsegaps(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsegaps_sample(h, i, n, level);
    return h;
}

void bench_pulsegaps(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsegaps-7-level-2", 64, start, pulsegaps(7, 2), 0xcdeba1fc341181ca);
    start = now_ns();
    measure("pulsegaps-7-level-5", 64, start, pulsegaps(7, 5), 0x4586156386f99a3d);
    start = now_ns();
    measure("pulsegaps-7-level-9", 64, start, pulsegaps(7, 9), 0x79c32be83f39ed4d);
    start = now_ns();
    measure("pulsegaps-7-level-14", 64, start, pulsegaps(7, 14), 0xdcc48df1f22f731f);
    start = now_ns();
    measure("pulsegaps-13-level-2", 64, start, pulsegaps(13, 2), 0xdb79d3c8ff4f39ff);
    start = now_ns();
    measure("pulsegaps-13-level-5", 64, start, pulsegaps(13, 5), 0xc9ce642b619c2e5b);
    start = now_ns();
    measure("pulsegaps-13-level-9", 64, start, pulsegaps(13, 9), 0x2ff5305c4ce6ce20);
    start = now_ns();
    measure("pulsegaps-13-level-14", 64, start, pulsegaps(13, 14), 0x78fd1b1b3b1f3daf);
    start = now_ns();
    measure("pulsegaps-20-level-2", 64, start, pulsegaps(20, 2), 0x760f58256d36eae7);
    start = now_ns();
    measure("pulsegaps-20-level-5", 64, start, pulsegaps(20, 5), 0xefd9bc1503a8cd45);
    start = now_ns();
    measure("pulsegaps-20-level-9", 64, start, pulsegaps(20, 9), 0xaeb26e54e5bac2c0);
    start = now_ns();
    measure("pulsegaps-20-level-14", 64, start, pulsegaps(20, 14), 0xa17d10ce969979ab);
    start = now_ns();
    measure("pulsegaps-32-level-2", 64, start, pulsegaps(32, 2), 0x35d3be2dac853f7e);
    start = now_ns();
    measure("pulsegaps-32-level-5", 64, start, pulsegaps(32, 5), 0x87d736991bc3d505);
    start = now_ns();
    measure("pulsegaps-32-level-9", 64, start, pulsegaps(32, 9), 0xe553b75002166e04);
    start = now_ns();
    measure("pulsegaps-32-level-14", 64, start, pulsegaps(32, 14), 0x2b7e09319d8b9637);
}
