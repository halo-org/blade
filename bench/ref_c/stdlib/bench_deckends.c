#define _POSIX_C_SOURCE 200809L
#include "deckends.h"
#include "../timer.h"

static uint64_t deckends(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = deckends_sample(h, i, n, reach);
    return h;
}

void bench_deckends(void) {
    uint64_t start;
    start = now_ns();
    measure("deckends-8-reach-4", 64, start, deckends(8, 4), 0x675e18d4841427a1);
    start = now_ns();
    measure("deckends-8-reach-5", 64, start, deckends(8, 5), 0x00aa706578d48547);
    start = now_ns();
    measure("deckends-8-reach-6", 64, start, deckends(8, 6), 0x87a32dc2078c2613);
    start = now_ns();
    measure("deckends-8-reach-8", 64, start, deckends(8, 8), 0x96bc5860b437c955);
    start = now_ns();
    measure("deckends-13-reach-4", 64, start, deckends(13, 4), 0x2c9408fb4b5f5fad);
    start = now_ns();
    measure("deckends-13-reach-5", 64, start, deckends(13, 5), 0xcd5227596dd80921);
    start = now_ns();
    measure("deckends-13-reach-6", 64, start, deckends(13, 6), 0xe7d407c6472283fd);
    start = now_ns();
    measure("deckends-13-reach-8", 64, start, deckends(13, 8), 0x885fd1f8958f2af1);
    start = now_ns();
    measure("deckends-21-reach-4", 64, start, deckends(21, 4), 0x8d71f6720ba815c3);
    start = now_ns();
    measure("deckends-21-reach-5", 64, start, deckends(21, 5), 0x0789ac81c522d689);
    start = now_ns();
    measure("deckends-21-reach-6", 64, start, deckends(21, 6), 0x296bc6c27b54c697);
    start = now_ns();
    measure("deckends-21-reach-8", 64, start, deckends(21, 8), 0xe0043e8747f0e10b);
    start = now_ns();
    measure("deckends-32-reach-4", 64, start, deckends(32, 4), 0x31e5c63421ac7e19);
    start = now_ns();
    measure("deckends-32-reach-5", 64, start, deckends(32, 5), 0xbd3358153582b1eb);
    start = now_ns();
    measure("deckends-32-reach-6", 64, start, deckends(32, 6), 0x14e2a19e73bcb99b);
    start = now_ns();
    measure("deckends-32-reach-8", 64, start, deckends(32, 8), 0x76a7ec4834943d51);
}
