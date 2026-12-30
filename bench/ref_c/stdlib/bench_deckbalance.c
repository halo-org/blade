#define _POSIX_C_SOURCE 200809L
#include "deckbalance.h"
#include "../timer.h"

static uint64_t deckbalance(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = deckbalance_sample(h, i, n, reach);
    return h;
}

void bench_deckbalance(void) {
    uint64_t start;
    start = now_ns();
    measure("deckbalance-8-reach-4", 64, start, deckbalance(8, 4), 0x60eb05d74514365f);
    start = now_ns();
    measure("deckbalance-8-reach-5", 64, start, deckbalance(8, 5), 0xf2a8610486ccdbf9);
    start = now_ns();
    measure("deckbalance-8-reach-6", 64, start, deckbalance(8, 6), 0x356ee92d65101bd3);
    start = now_ns();
    measure("deckbalance-8-reach-8", 64, start, deckbalance(8, 8), 0xad709cc73b83e10d);
    start = now_ns();
    measure("deckbalance-13-reach-4", 64, start, deckbalance(13, 4), 0xed9fa38b3c64f9b7);
    start = now_ns();
    measure("deckbalance-13-reach-5", 64, start, deckbalance(13, 5), 0x99c3dbd91f2e54df);
    start = now_ns();
    measure("deckbalance-13-reach-6", 64, start, deckbalance(13, 6), 0x08bd3a2d7d025057);
    start = now_ns();
    measure("deckbalance-13-reach-8", 64, start, deckbalance(13, 8), 0x868c9da55c37aef5);
    start = now_ns();
    measure("deckbalance-21-reach-4", 64, start, deckbalance(21, 4), 0x3abbdf2f4a74a673);
    start = now_ns();
    measure("deckbalance-21-reach-5", 64, start, deckbalance(21, 5), 0x03bc42fac671b50f);
    start = now_ns();
    measure("deckbalance-21-reach-6", 64, start, deckbalance(21, 6), 0x9678ece248ab768f);
    start = now_ns();
    measure("deckbalance-21-reach-8", 64, start, deckbalance(21, 8), 0xc7cf37ca11b430e1);
    start = now_ns();
    measure("deckbalance-32-reach-4", 64, start, deckbalance(32, 4), 0x8ec986e4ea300005);
    start = now_ns();
    measure("deckbalance-32-reach-5", 64, start, deckbalance(32, 5), 0xf426461bc23ea157);
    start = now_ns();
    measure("deckbalance-32-reach-6", 64, start, deckbalance(32, 6), 0xaf55a407cfea51a7);
    start = now_ns();
    measure("deckbalance-32-reach-8", 64, start, deckbalance(32, 8), 0xdf6393ed18fab4ad);
}
