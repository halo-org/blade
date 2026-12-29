#define _POSIX_C_SOURCE 200809L
#include "livekeys.h"
#include "../timer.h"

static uint64_t livekeys(unsigned width, unsigned kinds) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = livekeys_sample(h, i, width, kinds);
    return h;
}

void bench_livekeys(void) {
    uint64_t start;
    start = now_ns();
    measure("live-1-keys-3", 64, start, livekeys(1, 3), 0xa70d6c64992f771d);
    start = now_ns();
    measure("live-1-keys-8", 64, start, livekeys(1, 8), 0x990b16721b1d01af);
    start = now_ns();
    measure("live-1-keys-23", 64, start, livekeys(1, 23), 0x1b26873245f8a257);
    start = now_ns();
    measure("live-1-keys-64", 64, start, livekeys(1, 64), 0x8d446d2d2ca16de7);
    start = now_ns();
    measure("live-7-keys-3", 64, start, livekeys(7, 3), 0x41f41cd6ff5c5274);
    start = now_ns();
    measure("live-7-keys-8", 64, start, livekeys(7, 8), 0x688ee8bcba088e4c);
    start = now_ns();
    measure("live-7-keys-23", 64, start, livekeys(7, 23), 0x1c7dd84bf104c5c0);
    start = now_ns();
    measure("live-7-keys-64", 64, start, livekeys(7, 64), 0xa7a48a8f9d136074);
    start = now_ns();
    measure("live-16-keys-3", 64, start, livekeys(16, 3), 0x35172c14bccb3d18);
    start = now_ns();
    measure("live-16-keys-8", 64, start, livekeys(16, 8), 0xe3b781b669ac111c);
    start = now_ns();
    measure("live-16-keys-23", 64, start, livekeys(16, 23), 0x84fe34fee16205cb);
    start = now_ns();
    measure("live-16-keys-64", 64, start, livekeys(16, 64), 0xd3ec4a78e33bb830);
    start = now_ns();
    measure("live-31-keys-3", 64, start, livekeys(31, 3), 0x3a140f18dd012dd8);
    start = now_ns();
    measure("live-31-keys-8", 64, start, livekeys(31, 8), 0xa863ee576882ebbf);
    start = now_ns();
    measure("live-31-keys-23", 64, start, livekeys(31, 23), 0x8a7e56193fbc1a05);
    start = now_ns();
    measure("live-31-keys-64", 64, start, livekeys(31, 64), 0x6a0ca47b039a4f0);
}
