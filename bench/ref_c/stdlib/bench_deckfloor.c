#define _POSIX_C_SOURCE 200809L
#include "deckfloor.h"
#include "../timer.h"

static uint64_t deckfloor(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = deckfloor_sample(h, i, n, reach);
    return h;
}

void bench_deckfloor(void) {
    uint64_t start;
    start = now_ns();
    measure("deckfloor-8-reach-4", 64, start, deckfloor(8, 4), 0x0190c793f6c3b031);
    start = now_ns();
    measure("deckfloor-8-reach-5", 64, start, deckfloor(8, 5), 0xf02e08b9730691a9);
    start = now_ns();
    measure("deckfloor-8-reach-6", 64, start, deckfloor(8, 6), 0x76651a42b0707b5d);
    start = now_ns();
    measure("deckfloor-8-reach-8", 64, start, deckfloor(8, 8), 0x1e8eedd58da8304d);
    start = now_ns();
    measure("deckfloor-13-reach-4", 64, start, deckfloor(13, 4), 0xcf9779ca0592e79f);
    start = now_ns();
    measure("deckfloor-13-reach-5", 64, start, deckfloor(13, 5), 0xde205a491ce8502f);
    start = now_ns();
    measure("deckfloor-13-reach-6", 64, start, deckfloor(13, 6), 0xc2c2869e17e581f5);
    start = now_ns();
    measure("deckfloor-13-reach-8", 64, start, deckfloor(13, 8), 0x0dd767adaa9a4fb9);
    start = now_ns();
    measure("deckfloor-21-reach-4", 64, start, deckfloor(21, 4), 0x14fb2d1d5dc9142b);
    start = now_ns();
    measure("deckfloor-21-reach-5", 64, start, deckfloor(21, 5), 0xf419c77438a7ba3b);
    start = now_ns();
    measure("deckfloor-21-reach-6", 64, start, deckfloor(21, 6), 0xb2cd4e5f87658227);
    start = now_ns();
    measure("deckfloor-21-reach-8", 64, start, deckfloor(21, 8), 0xd23ef65664d4a489);
    start = now_ns();
    measure("deckfloor-32-reach-4", 64, start, deckfloor(32, 4), 0x729b39a871197ce7);
    start = now_ns();
    measure("deckfloor-32-reach-5", 64, start, deckfloor(32, 5), 0xdfb1c30fef526301);
    start = now_ns();
    measure("deckfloor-32-reach-6", 64, start, deckfloor(32, 6), 0x3e9115d6933945b3);
    start = now_ns();
    measure("deckfloor-32-reach-8", 64, start, deckfloor(32, 8), 0x77acbfd2d6d2bbe1);
}
