#define _POSIX_C_SOURCE 200809L
#include "deckpark.h"
#include "../timer.h"

static uint64_t deckpark(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = deckpark_sample(h, i, n, reach);
    return h;
}

void bench_deckpark(void) {
    uint64_t start;
    start = now_ns();
    measure("deckpark-8-reach-4", 64, start, deckpark(8, 4), 0x3d12dad11183ebe3);
    start = now_ns();
    measure("deckpark-8-reach-5", 64, start, deckpark(8, 5), 0x17c420cf37282102);
    start = now_ns();
    measure("deckpark-8-reach-6", 64, start, deckpark(8, 6), 0xb94f002346105e49);
    start = now_ns();
    measure("deckpark-8-reach-8", 64, start, deckpark(8, 8), 0x5961aea03676b76e);
    start = now_ns();
    measure("deckpark-13-reach-4", 64, start, deckpark(13, 4), 0xa28976a1e1e4f1c7);
    start = now_ns();
    measure("deckpark-13-reach-5", 64, start, deckpark(13, 5), 0xef2882dcd9e1578f);
    start = now_ns();
    measure("deckpark-13-reach-6", 64, start, deckpark(13, 6), 0xcef83fdbc83123b9);
    start = now_ns();
    measure("deckpark-13-reach-8", 64, start, deckpark(13, 8), 0xc6d2dd662c00415f);
    start = now_ns();
    measure("deckpark-21-reach-4", 64, start, deckpark(21, 4), 0xcf329791344a9774);
    start = now_ns();
    measure("deckpark-21-reach-5", 64, start, deckpark(21, 5), 0xc20f827593f1f904);
    start = now_ns();
    measure("deckpark-21-reach-6", 64, start, deckpark(21, 6), 0x80094ba45eb01e2b);
    start = now_ns();
    measure("deckpark-21-reach-8", 64, start, deckpark(21, 8), 0x9c8a1067b0f24562);
    start = now_ns();
    measure("deckpark-32-reach-4", 64, start, deckpark(32, 4), 0xf119215541c2c1a5);
    start = now_ns();
    measure("deckpark-32-reach-5", 64, start, deckpark(32, 5), 0x28435accfa4ebe3d);
    start = now_ns();
    measure("deckpark-32-reach-6", 64, start, deckpark(32, 6), 0xe813a7eb3faec4f3);
    start = now_ns();
    measure("deckpark-32-reach-8", 64, start, deckpark(32, 8), 0xa0c5dcc2e4c14788);
}
