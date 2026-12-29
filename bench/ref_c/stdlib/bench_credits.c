#define _POSIX_C_SOURCE 200809L
#include "credits.h"
#include "../timer.h"

static uint64_t credits(uint64_t x, uint64_t y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 256; ++i) h = credits_sample(h, i, x, y);
    return h;
}

void bench_credits(void) {
    uint64_t start;
    start = now_ns();
    measure("credit-0-conn", 256, start, credits(0, 0), 0xade6c5341a8e109d);
    start = now_ns();
    measure("credit-0-stream", 256, start, credits(0, 1), 0xdbbf45a2c3f704d);
    start = now_ns();
    measure("credit-0-connbit", 256, start, credits(0, 2), 0x7dbaf9a60065809d);
    start = now_ns();
    measure("credit-0-streambit", 256, start, credits(0, 3), 0xe83d865c0fcbc4d);
    start = now_ns();
    measure("credit-1-conn", 256, start, credits(1, 0), 0x769687a8db628e6a);
    start = now_ns();
    measure("credit-1-stream", 256, start, credits(1, 1), 0xed6b3ec6cdca21b);
    start = now_ns();
    measure("credit-1-connbit", 256, start, credits(1, 2), 0x5f170fd23c17ba6a);
    start = now_ns();
    measure("credit-1-streambit", 256, start, credits(1, 3), 0x85b287d48a25791b);
    start = now_ns();
    measure("credit-65535-conn", 256, start, credits(65535, 0), 0x65ca24186df76064);
    start = now_ns();
    measure("credit-65535-stream", 256, start, credits(65535, 1), 0x2413dad78ccedd41);
    start = now_ns();
    measure("credit-65535-connbit", 256, start, credits(65535, 2), 0xe44f791af80de564);
    start = now_ns();
    measure("credit-65535-streambit", 256, start, credits(65535, 3), 0x3cb4df5bcc80e341);
    start = now_ns();
    measure("credit-2147483647-conn", 256, start, credits(2147483647, 0), 0xf8fb4ad818445924);
    start = now_ns();
    measure("credit-2147483647-stream", 256, start, credits(2147483647, 1), 0x2da982d149c1fab1);
    start = now_ns();
    measure("credit-2147483647-connbit", 256, start, credits(2147483647, 2), 0x5b27f9bdcb2cec24);
    start = now_ns();
    measure("credit-2147483647-streambit", 256, start, credits(2147483647, 3), 0x77ece0a7f7e6a0b1);
}
