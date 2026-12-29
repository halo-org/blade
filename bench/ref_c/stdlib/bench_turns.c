#define _POSIX_C_SOURCE 200809L
#include "turns.h"
#include "../timer.h"

static uint64_t turns(uint64_t x, uint64_t y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) h = turns_sample(h, i, x, y);
    return h;
}

void bench_turns(void) {
    uint64_t start;
    start = now_ns();
    measure("turn-0-push-1", 128, start, turns(0, 1), 0xc61594fdbac71281);
    start = now_ns();
    measure("turn-0-push-2", 128, start, turns(0, 2), 0x5b879b3769746901);
    start = now_ns();
    measure("turn-0-push-31", 128, start, turns(0, 31), 0x8f8dbf2ea3447681);
    start = now_ns();
    measure("turn-0-push-65", 128, start, turns(0, 65), 0x8e7868c30b5c4281);
    start = now_ns();
    measure("turn-1-push-1", 128, start, turns(1, 1), 0x20ac58eb7a36b301);
    start = now_ns();
    measure("turn-1-push-2", 128, start, turns(1, 2), 0x63b51ee1f8da2d01);
    start = now_ns();
    measure("turn-1-push-31", 128, start, turns(1, 31), 0x181c91f58843ab01);
    start = now_ns();
    measure("turn-1-push-65", 128, start, turns(1, 65), 0x1f836ec4223a1301);
    start = now_ns();
    measure("turn-31-push-1", 128, start, turns(31, 1), 0x6becb48a08dd6481);
    start = now_ns();
    measure("turn-31-push-2", 128, start, turns(31, 2), 0x1083e918c0429e81);
    start = now_ns();
    measure("turn-31-push-31", 128, start, turns(31, 31), 0x6f59819a84c7d001);
    start = now_ns();
    measure("turn-31-push-65", 128, start, turns(31, 65), 0xdd0067aca53fb301);
    start = now_ns();
    measure("turn-64-push-1", 128, start, turns(64, 1), 0xe976d314e5320701);
    start = now_ns();
    measure("turn-64-push-2", 128, start, turns(64, 2), 0xa0d0f8fd47c14c01);
    start = now_ns();
    measure("turn-64-push-31", 128, start, turns(64, 31), 0x0539d3986c027501);
    start = now_ns();
    measure("turn-64-push-65", 128, start, turns(64, 65), 0x6fcb8ba2c04aef81);
}
