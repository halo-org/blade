#define _POSIX_C_SOURCE 200809L
#include "trickplay.h"
#include "../timer.h"

static uint64_t trickplay(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = trickplay_sample(h, i, n, reach);
    return h;
}

void bench_trickplay(void) {
    uint64_t start;
    start = now_ns();
    measure("trickplay-8-reach-4", 64, start, trickplay(8, 4), 0x6268210d675c959c);
    start = now_ns();
    measure("trickplay-8-reach-5", 64, start, trickplay(8, 5), 0x7734a1d07c5a3cc1);
    start = now_ns();
    measure("trickplay-8-reach-6", 64, start, trickplay(8, 6), 0xca995f361dfa1527);
    start = now_ns();
    measure("trickplay-8-reach-8", 64, start, trickplay(8, 8), 0x680fc17c6cd8a78a);
    start = now_ns();
    measure("trickplay-13-reach-4", 64, start, trickplay(13, 4), 0x260e47110981af35);
    start = now_ns();
    measure("trickplay-13-reach-5", 64, start, trickplay(13, 5), 0x5239edaf203c3d08);
    start = now_ns();
    measure("trickplay-13-reach-6", 64, start, trickplay(13, 6), 0xeba4bcdb1fed7fba);
    start = now_ns();
    measure("trickplay-13-reach-8", 64, start, trickplay(13, 8), 0xe9379f41b54bda74);
    start = now_ns();
    measure("trickplay-21-reach-4", 64, start, trickplay(21, 4), 0x4bbcea5aac7452b7);
    start = now_ns();
    measure("trickplay-21-reach-5", 64, start, trickplay(21, 5), 0x3c9bec5423df905d);
    start = now_ns();
    measure("trickplay-21-reach-6", 64, start, trickplay(21, 6), 0x0456fba7d338664c);
    start = now_ns();
    measure("trickplay-21-reach-8", 64, start, trickplay(21, 8), 0x08e795fbe8fafe52);
    start = now_ns();
    measure("trickplay-32-reach-4", 64, start, trickplay(32, 4), 0x8575992603955c36);
    start = now_ns();
    measure("trickplay-32-reach-5", 64, start, trickplay(32, 5), 0x6afe8893979d5cf9);
    start = now_ns();
    measure("trickplay-32-reach-6", 64, start, trickplay(32, 6), 0xbfe2d4ce692e128a);
    start = now_ns();
    measure("trickplay-32-reach-8", 64, start, trickplay(32, 8), 0x41165b0797ac9302);
}
