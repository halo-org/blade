#define _POSIX_C_SOURCE 200809L
#include "cardmex.h"
#include "../timer.h"

static uint64_t cardmex(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = cardmex_sample(h, i, n, reach);
    return h;
}

void bench_cardmex(void) {
    uint64_t start;
    start = now_ns();
    measure("cardmex-8-reach-4", 64, start, cardmex(8, 4), 0x101dbf0c5870a64b);
    start = now_ns();
    measure("cardmex-8-reach-5", 64, start, cardmex(8, 5), 0x316e80033520805f);
    start = now_ns();
    measure("cardmex-8-reach-6", 64, start, cardmex(8, 6), 0xf4c59e1738e310fb);
    start = now_ns();
    measure("cardmex-8-reach-8", 64, start, cardmex(8, 8), 0x4fc44d2dfd2f7c9d);
    start = now_ns();
    measure("cardmex-13-reach-4", 64, start, cardmex(13, 4), 0x1bf8fcb065a0211f);
    start = now_ns();
    measure("cardmex-13-reach-5", 64, start, cardmex(13, 5), 0x5c4b9108541d840d);
    start = now_ns();
    measure("cardmex-13-reach-6", 64, start, cardmex(13, 6), 0x1f8f949a35b2ce29);
    start = now_ns();
    measure("cardmex-13-reach-8", 64, start, cardmex(13, 8), 0xb37159ca72ea6461);
    start = now_ns();
    measure("cardmex-21-reach-4", 64, start, cardmex(21, 4), 0xae2b9c6a956242c1);
    start = now_ns();
    measure("cardmex-21-reach-5", 64, start, cardmex(21, 5), 0x58d006055ed029ff);
    start = now_ns();
    measure("cardmex-21-reach-6", 64, start, cardmex(21, 6), 0xd14f081f7efa47a1);
    start = now_ns();
    measure("cardmex-21-reach-8", 64, start, cardmex(21, 8), 0x4ee44f3cbbd89505);
    start = now_ns();
    measure("cardmex-32-reach-4", 64, start, cardmex(32, 4), 0xe08e5c43ffdc3771);
    start = now_ns();
    measure("cardmex-32-reach-5", 64, start, cardmex(32, 5), 0xf47692a2f1f3df9f);
    start = now_ns();
    measure("cardmex-32-reach-6", 64, start, cardmex(32, 6), 0xe83683f05ec3a217);
    start = now_ns();
    measure("cardmex-32-reach-8", 64, start, cardmex(32, 8), 0x2f73672712c46567);
}
