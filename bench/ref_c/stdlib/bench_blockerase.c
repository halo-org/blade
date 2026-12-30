#define _POSIX_C_SOURCE 200809L
#include "blockerase.h"
#include "../timer.h"

static uint64_t blockerase(unsigned n, unsigned block) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = blockerase_sample(h, i, n, block);
    return h;
}

void bench_blockerase(void) {
    uint64_t start;
    start = now_ns();
    measure("blockerase-7-block-2", 64, start, blockerase(7, 2), 0x8ca4cc86595ea81a);
    start = now_ns();
    measure("blockerase-7-block-3", 64, start, blockerase(7, 3), 0xf93fe57241c6a23e);
    start = now_ns();
    measure("blockerase-7-block-4", 64, start, blockerase(7, 4), 0xca1aef1c67a25eb4);
    start = now_ns();
    measure("blockerase-7-block-5", 64, start, blockerase(7, 5), 0x9d3534fae1b37588);
    start = now_ns();
    measure("blockerase-11-block-2", 64, start, blockerase(11, 2), 0xcb23236f59c8b736);
    start = now_ns();
    measure("blockerase-11-block-3", 64, start, blockerase(11, 3), 0x3e745eb49925e255);
    start = now_ns();
    measure("blockerase-11-block-4", 64, start, blockerase(11, 4), 0xcf47dc92aee5a273);
    start = now_ns();
    measure("blockerase-11-block-5", 64, start, blockerase(11, 5), 0xaf8fca24d4dd90c9);
    start = now_ns();
    measure("blockerase-19-block-2", 64, start, blockerase(19, 2), 0x77316e8a24849f8d);
    start = now_ns();
    measure("blockerase-19-block-3", 64, start, blockerase(19, 3), 0x95ec6d6db3aa631f);
    start = now_ns();
    measure("blockerase-19-block-4", 64, start, blockerase(19, 4), 0x0aed0bcd968a2a9f);
    start = now_ns();
    measure("blockerase-19-block-5", 64, start, blockerase(19, 5), 0x61bf0607f8626f51);
    start = now_ns();
    measure("blockerase-36-block-2", 64, start, blockerase(36, 2), 0x4133be8164364865);
    start = now_ns();
    measure("blockerase-36-block-3", 64, start, blockerase(36, 3), 0x950403f4d7b13526);
    start = now_ns();
    measure("blockerase-36-block-4", 64, start, blockerase(36, 4), 0xf79fb0a20479d9c2);
    start = now_ns();
    measure("blockerase-36-block-5", 64, start, blockerase(36, 5), 0x94dd2aa04f4baba8);
}
