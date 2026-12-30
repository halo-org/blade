#define _POSIX_C_SOURCE 200809L
#include "deckorbit.h"
#include "../timer.h"

static uint64_t deckorbit(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = deckorbit_sample(h, i, n, reach);
    return h;
}

void bench_deckorbit(void) {
    uint64_t start;
    start = now_ns();
    measure("deckorbit-8-reach-4", 64, start, deckorbit(8, 4), 0xed166c8b2ba81ffb);
    start = now_ns();
    measure("deckorbit-8-reach-5", 64, start, deckorbit(8, 5), 0xb2f1949dfdca6ca3);
    start = now_ns();
    measure("deckorbit-8-reach-6", 64, start, deckorbit(8, 6), 0x1bdfa62a29e0ab6e);
    start = now_ns();
    measure("deckorbit-8-reach-8", 64, start, deckorbit(8, 8), 0x633f880ecba76e90);
    start = now_ns();
    measure("deckorbit-13-reach-4", 64, start, deckorbit(13, 4), 0x6e0d433459c9d1dd);
    start = now_ns();
    measure("deckorbit-13-reach-5", 64, start, deckorbit(13, 5), 0x2f63581dec64ed0d);
    start = now_ns();
    measure("deckorbit-13-reach-6", 64, start, deckorbit(13, 6), 0x5a7d01f8580d532f);
    start = now_ns();
    measure("deckorbit-13-reach-8", 64, start, deckorbit(13, 8), 0x34ba2cb7718b49a5);
    start = now_ns();
    measure("deckorbit-21-reach-4", 64, start, deckorbit(21, 4), 0x85c49ca549457f19);
    start = now_ns();
    measure("deckorbit-21-reach-5", 64, start, deckorbit(21, 5), 0xe68887aa2196500f);
    start = now_ns();
    measure("deckorbit-21-reach-6", 64, start, deckorbit(21, 6), 0x4af2a5c9f775d816);
    start = now_ns();
    measure("deckorbit-21-reach-8", 64, start, deckorbit(21, 8), 0x5d2e6990ba5813d4);
    start = now_ns();
    measure("deckorbit-32-reach-4", 64, start, deckorbit(32, 4), 0x85d6c30db7b662d2);
    start = now_ns();
    measure("deckorbit-32-reach-5", 64, start, deckorbit(32, 5), 0xadf3a16b67189689);
    start = now_ns();
    measure("deckorbit-32-reach-6", 64, start, deckorbit(32, 6), 0xc41653c2a081982e);
    start = now_ns();
    measure("deckorbit-32-reach-8", 64, start, deckorbit(32, 8), 0xef6c17d168ee58e9);
}
