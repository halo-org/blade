#define _POSIX_C_SOURCE 200809L
#include "deckmerge.h"
#include "../timer.h"

static uint64_t deckmerge(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = deckmerge_sample(h, i, n, reach);
    return h;
}

void bench_deckmerge(void) {
    uint64_t start;
    start = now_ns();
    measure("deckmerge-8-reach-4", 64, start, deckmerge(8, 4), 0xbdfe46730ad78579);
    start = now_ns();
    measure("deckmerge-8-reach-5", 64, start, deckmerge(8, 5), 0xf45ce278bf44cf81);
    start = now_ns();
    measure("deckmerge-8-reach-6", 64, start, deckmerge(8, 6), 0x5816352bbd72ae27);
    start = now_ns();
    measure("deckmerge-8-reach-8", 64, start, deckmerge(8, 8), 0x403d9125cd7157d3);
    start = now_ns();
    measure("deckmerge-13-reach-4", 64, start, deckmerge(13, 4), 0xf30a1037ef6d9af3);
    start = now_ns();
    measure("deckmerge-13-reach-5", 64, start, deckmerge(13, 5), 0xf845c55c099ec487);
    start = now_ns();
    measure("deckmerge-13-reach-6", 64, start, deckmerge(13, 6), 0x8264fe6ca53308a7);
    start = now_ns();
    measure("deckmerge-13-reach-8", 64, start, deckmerge(13, 8), 0xda15f9ef1e9355b7);
    start = now_ns();
    measure("deckmerge-21-reach-4", 64, start, deckmerge(21, 4), 0xe18d5d4b26b51199);
    start = now_ns();
    measure("deckmerge-21-reach-5", 64, start, deckmerge(21, 5), 0x6e91a6f13fcbea6b);
    start = now_ns();
    measure("deckmerge-21-reach-6", 64, start, deckmerge(21, 6), 0x169cb2e3fd055523);
    start = now_ns();
    measure("deckmerge-21-reach-8", 64, start, deckmerge(21, 8), 0x95c2c8d1923e1527);
    start = now_ns();
    measure("deckmerge-32-reach-4", 64, start, deckmerge(32, 4), 0x578bd23d928f2583);
    start = now_ns();
    measure("deckmerge-32-reach-5", 64, start, deckmerge(32, 5), 0xbe5722f9021f79e7);
    start = now_ns();
    measure("deckmerge-32-reach-6", 64, start, deckmerge(32, 6), 0xfae740cb076935d5);
    start = now_ns();
    measure("deckmerge-32-reach-8", 64, start, deckmerge(32, 8), 0x5adfc7e778311381);
}
