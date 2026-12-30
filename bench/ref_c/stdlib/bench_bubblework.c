#define _POSIX_C_SOURCE 200809L
#include "bubblework.h"
#include "../timer.h"

static uint64_t bubblework(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = bubblework_sample(h, i, n, reach);
    return h;
}

void bench_bubblework(void) {
    uint64_t start;
    start = now_ns();
    measure("bubblework-8-reach-4", 64, start, bubblework(8, 4), 0x102aed59d0753f3b);
    start = now_ns();
    measure("bubblework-8-reach-5", 64, start, bubblework(8, 5), 0xa9b1339219e37e37);
    start = now_ns();
    measure("bubblework-8-reach-6", 64, start, bubblework(8, 6), 0x22341ae94c93da07);
    start = now_ns();
    measure("bubblework-8-reach-8", 64, start, bubblework(8, 8), 0x859e5c0f994c18f5);
    start = now_ns();
    measure("bubblework-13-reach-4", 64, start, bubblework(13, 4), 0x857f42d0dc8ef6ed);
    start = now_ns();
    measure("bubblework-13-reach-5", 64, start, bubblework(13, 5), 0x76ebcc672a8276a1);
    start = now_ns();
    measure("bubblework-13-reach-6", 64, start, bubblework(13, 6), 0xd06fca5b2aa598cf);
    start = now_ns();
    measure("bubblework-13-reach-8", 64, start, bubblework(13, 8), 0x2f9cce8661d423ed);
    start = now_ns();
    measure("bubblework-21-reach-4", 64, start, bubblework(21, 4), 0x6665f77bdfbb90b1);
    start = now_ns();
    measure("bubblework-21-reach-5", 64, start, bubblework(21, 5), 0x85217a94f39d48ff);
    start = now_ns();
    measure("bubblework-21-reach-6", 64, start, bubblework(21, 6), 0x29f507cf5a9fda03);
    start = now_ns();
    measure("bubblework-21-reach-8", 64, start, bubblework(21, 8), 0x0c002495691f2cc1);
    start = now_ns();
    measure("bubblework-32-reach-4", 64, start, bubblework(32, 4), 0x330e8dfb4872ceef);
    start = now_ns();
    measure("bubblework-32-reach-5", 64, start, bubblework(32, 5), 0x89a46eb4177e8085);
    start = now_ns();
    measure("bubblework-32-reach-6", 64, start, bubblework(32, 6), 0x2359949ac48840c5);
    start = now_ns();
    measure("bubblework-32-reach-8", 64, start, bubblework(32, 8), 0xc1563ebb2886f7c3);
}
