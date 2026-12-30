#define _POSIX_C_SOURCE 200809L
#include "deckruns.h"
#include "../timer.h"

static uint64_t deckruns(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = deckruns_sample(h, i, n, reach);
    return h;
}

void bench_deckruns(void) {
    uint64_t start;
    start = now_ns();
    measure("deckruns-8-reach-4", 64, start, deckruns(8, 4), 0x08dfb827fb69cb16);
    start = now_ns();
    measure("deckruns-8-reach-5", 64, start, deckruns(8, 5), 0x7ee86b6d9f6d375b);
    start = now_ns();
    measure("deckruns-8-reach-6", 64, start, deckruns(8, 6), 0xb61d8ec8236cf579);
    start = now_ns();
    measure("deckruns-8-reach-8", 64, start, deckruns(8, 8), 0xf50b9e61ada8da64);
    start = now_ns();
    measure("deckruns-13-reach-4", 64, start, deckruns(13, 4), 0x4fcfa28e957a37e6);
    start = now_ns();
    measure("deckruns-13-reach-5", 64, start, deckruns(13, 5), 0x626059d2802208df);
    start = now_ns();
    measure("deckruns-13-reach-6", 64, start, deckruns(13, 6), 0x36cfadcaff0dbd49);
    start = now_ns();
    measure("deckruns-13-reach-8", 64, start, deckruns(13, 8), 0x19ad0eeb424802b2);
    start = now_ns();
    measure("deckruns-21-reach-4", 64, start, deckruns(21, 4), 0xd4f2a15b40e15772);
    start = now_ns();
    measure("deckruns-21-reach-5", 64, start, deckruns(21, 5), 0xad4eda07ae6dc6a9);
    start = now_ns();
    measure("deckruns-21-reach-6", 64, start, deckruns(21, 6), 0xc7af1779b283bcad);
    start = now_ns();
    measure("deckruns-21-reach-8", 64, start, deckruns(21, 8), 0x0298970b163c767e);
    start = now_ns();
    measure("deckruns-32-reach-4", 64, start, deckruns(32, 4), 0x550de540aa2e63a4);
    start = now_ns();
    measure("deckruns-32-reach-5", 64, start, deckruns(32, 5), 0xe7e2c3bd92d7424d);
    start = now_ns();
    measure("deckruns-32-reach-6", 64, start, deckruns(32, 6), 0xa13183942581cea5);
    start = now_ns();
    measure("deckruns-32-reach-8", 64, start, deckruns(32, 8), 0x887e058577efd9ac);
}
