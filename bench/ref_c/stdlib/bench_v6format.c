#define _POSIX_C_SOURCE 200809L
#include "v6format.h"
#include "../timer.h"

static uint64_t v6format(uint64_t x, uint64_t y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) h = v6format_sample(h, i, x, y);
    return h;
}

void bench_v6format(void) {
    uint64_t start;
    start = now_ns();
    measure("v6-gap-1-room-1", 128, start, v6format(1, 1), 0x18be70d7e2d2e9fb);
    start = now_ns();
    measure("v6-gap-1-room-8", 128, start, v6format(1, 8), 0xa792fa50107ed0a8);
    start = now_ns();
    measure("v6-gap-1-room-19", 128, start, v6format(1, 19), 0x132c7d5dbd580740);
    start = now_ns();
    measure("v6-gap-1-room-42", 128, start, v6format(1, 42), 0xb0c2ab3a449de7ba);
    start = now_ns();
    measure("v6-gap-2-room-1", 128, start, v6format(2, 1), 0xa6099c3bfe36cb4b);
    start = now_ns();
    measure("v6-gap-2-room-8", 128, start, v6format(2, 8), 0xf3bde927ea2005bf);
    start = now_ns();
    measure("v6-gap-2-room-19", 128, start, v6format(2, 19), 0x42368a3a0c171dcd);
    start = now_ns();
    measure("v6-gap-2-room-42", 128, start, v6format(2, 42), 0x784805a0e3826d5c);
    start = now_ns();
    measure("v6-gap-3-room-1", 128, start, v6format(3, 1), 0xd9ae914277831a5b);
    start = now_ns();
    measure("v6-gap-3-room-8", 128, start, v6format(3, 8), 0x9084df27491da728);
    start = now_ns();
    measure("v6-gap-3-room-19", 128, start, v6format(3, 19), 0x919ed4ef50c06ed4);
    start = now_ns();
    measure("v6-gap-3-room-42", 128, start, v6format(3, 42), 0x2328fa2a2fef37ac);
    start = now_ns();
    measure("v6-gap-4-room-1", 128, start, v6format(4, 1), 0x186546564eef4631);
    start = now_ns();
    measure("v6-gap-4-room-8", 128, start, v6format(4, 8), 0xf28c99c1527236d4);
    start = now_ns();
    measure("v6-gap-4-room-19", 128, start, v6format(4, 19), 0xf6e7082b1886dcf1);
    start = now_ns();
    measure("v6-gap-4-room-42", 128, start, v6format(4, 42), 0x07dc9fe549c3505b);
}
