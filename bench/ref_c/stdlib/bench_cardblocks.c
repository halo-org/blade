#define _POSIX_C_SOURCE 200809L
#include "cardblocks.h"
#include "../timer.h"

static uint64_t cardblocks(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = cardblocks_sample(h, i, n, reach);
    return h;
}

void bench_cardblocks(void) {
    uint64_t start;
    start = now_ns();
    measure("cardblocks-8-reach-4", 64, start, cardblocks(8, 4), 0x544b3c2ad670e739);
    start = now_ns();
    measure("cardblocks-8-reach-5", 64, start, cardblocks(8, 5), 0x3ddd137085b5e7b9);
    start = now_ns();
    measure("cardblocks-8-reach-6", 64, start, cardblocks(8, 6), 0x4c741b9db094d1a1);
    start = now_ns();
    measure("cardblocks-8-reach-8", 64, start, cardblocks(8, 8), 0x0eefb0bd1fca6f4f);
    start = now_ns();
    measure("cardblocks-13-reach-4", 64, start, cardblocks(13, 4), 0xe1658328f0078db5);
    start = now_ns();
    measure("cardblocks-13-reach-5", 64, start, cardblocks(13, 5), 0xa2a7f24f401b2765);
    start = now_ns();
    measure("cardblocks-13-reach-6", 64, start, cardblocks(13, 6), 0x316a6f6482260835);
    start = now_ns();
    measure("cardblocks-13-reach-8", 64, start, cardblocks(13, 8), 0xf4361fb030856393);
    start = now_ns();
    measure("cardblocks-21-reach-4", 64, start, cardblocks(21, 4), 0xd90f4f89276699d7);
    start = now_ns();
    measure("cardblocks-21-reach-5", 64, start, cardblocks(21, 5), 0x14b43bd3aec68f37);
    start = now_ns();
    measure("cardblocks-21-reach-6", 64, start, cardblocks(21, 6), 0xb57e9d60a878685b);
    start = now_ns();
    measure("cardblocks-21-reach-8", 64, start, cardblocks(21, 8), 0x1fd10a6d4aecb4c3);
    start = now_ns();
    measure("cardblocks-32-reach-4", 64, start, cardblocks(32, 4), 0x21365287e2dce93d);
    start = now_ns();
    measure("cardblocks-32-reach-5", 64, start, cardblocks(32, 5), 0x83418bb3ff73d7a3);
    start = now_ns();
    measure("cardblocks-32-reach-6", 64, start, cardblocks(32, 6), 0x67a1c59f16f628f5);
    start = now_ns();
    measure("cardblocks-32-reach-8", 64, start, cardblocks(32, 8), 0x9a15bdad0ed5c96b);
}
