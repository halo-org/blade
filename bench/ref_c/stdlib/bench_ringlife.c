#define _POSIX_C_SOURCE 200809L
#include "ringlife.h"
#include "../timer.h"

static uint64_t ringlife(unsigned n, unsigned rule) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = ringlife_sample(h, i, n, rule);
    return h;
}

void bench_ringlife(void) {
    uint64_t start;
    start = now_ns();
    measure("ringlife-7-rule-30", 64, start, ringlife(7, 30), 0xed4182361bbbb3df);
    start = now_ns();
    measure("ringlife-7-rule-90", 64, start, ringlife(7, 90), 0x44cb5f3504c5b60b);
    start = now_ns();
    measure("ringlife-7-rule-110", 64, start, ringlife(7, 110), 0xba72ad7b45a0b147);
    start = now_ns();
    measure("ringlife-7-rule-184", 64, start, ringlife(7, 184), 0xf3bea2bb5813ae3a);
    start = now_ns();
    measure("ringlife-15-rule-30", 64, start, ringlife(15, 30), 0x308610c34a208c00);
    start = now_ns();
    measure("ringlife-15-rule-90", 64, start, ringlife(15, 90), 0x4d9e089b57a453a9);
    start = now_ns();
    measure("ringlife-15-rule-110", 64, start, ringlife(15, 110), 0x289cd89b5379b0b);
    start = now_ns();
    measure("ringlife-15-rule-184", 64, start, ringlife(15, 184), 0x1c3265b3f1836ed);
    start = now_ns();
    measure("ringlife-31-rule-30", 64, start, ringlife(31, 30), 0x6b0a24a8529b5c21);
    start = now_ns();
    measure("ringlife-31-rule-90", 64, start, ringlife(31, 90), 0x4ee569e1cc20a549);
    start = now_ns();
    measure("ringlife-31-rule-110", 64, start, ringlife(31, 110), 0x404928537e5dc922);
    start = now_ns();
    measure("ringlife-31-rule-184", 64, start, ringlife(31, 184), 0xbdf8486e93aadfbc);
    start = now_ns();
    measure("ringlife-63-rule-30", 64, start, ringlife(63, 30), 0x30b6626e36779c4a);
    start = now_ns();
    measure("ringlife-63-rule-90", 64, start, ringlife(63, 90), 0xa88a35d2debbee54);
    start = now_ns();
    measure("ringlife-63-rule-110", 64, start, ringlife(63, 110), 0xcc77d4360fc44f0a);
    start = now_ns();
    measure("ringlife-63-rule-184", 64, start, ringlife(63, 184), 0xde895ea39fd161ed);
}
