#define _POSIX_C_SOURCE 200809L
#include "lightmap.h"
#include "../timer.h"

static uint64_t lightmap(unsigned n, unsigned density) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = lightmap_sample(h, i, n, density);
    return h;
}

void bench_lightmap(void) {
    uint64_t start;
    start = now_ns();
    measure("lightmap-4-density-0", 64, start, lightmap(4, 0), 0x79fccfb379cb4c22);
    start = now_ns();
    measure("lightmap-4-density-2", 64, start, lightmap(4, 2), 0xfc139bac19e64cf);
    start = now_ns();
    measure("lightmap-4-density-6", 64, start, lightmap(4, 6), 0x546aed4d8cfeaa4a);
    start = now_ns();
    measure("lightmap-4-density-11", 64, start, lightmap(4, 11), 0x7878ba35830defa);
    start = now_ns();
    measure("lightmap-5-density-0", 64, start, lightmap(5, 0), 0xc65c7a0f6760aab5);
    start = now_ns();
    measure("lightmap-5-density-2", 64, start, lightmap(5, 2), 0xebf9333549f007c);
    start = now_ns();
    measure("lightmap-5-density-6", 64, start, lightmap(5, 6), 0x8ebd6b362f3af9f0);
    start = now_ns();
    measure("lightmap-5-density-11", 64, start, lightmap(5, 11), 0xdc508747dc6d045a);
    start = now_ns();
    measure("lightmap-7-density-0", 64, start, lightmap(7, 0), 0xa8db8454cffcb020);
    start = now_ns();
    measure("lightmap-7-density-2", 64, start, lightmap(7, 2), 0x6a13f8ff9d80dc3e);
    start = now_ns();
    measure("lightmap-7-density-6", 64, start, lightmap(7, 6), 0x89e56aa68bf33930);
    start = now_ns();
    measure("lightmap-7-density-11", 64, start, lightmap(7, 11), 0x988dfb5f109e53d);
    start = now_ns();
    measure("lightmap-8-density-0", 64, start, lightmap(8, 0), 0x3def73755ff43ef9);
    start = now_ns();
    measure("lightmap-8-density-2", 64, start, lightmap(8, 2), 0xb0e752c6056ec465);
    start = now_ns();
    measure("lightmap-8-density-6", 64, start, lightmap(8, 6), 0x5ce5638099ed783a);
    start = now_ns();
    measure("lightmap-8-density-11", 64, start, lightmap(8, 11), 0x853f01ab0dfbd940);
}
