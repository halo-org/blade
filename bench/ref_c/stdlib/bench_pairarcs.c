#define _POSIX_C_SOURCE 200809L
#include "pairarcs.h"
#include "../timer.h"

static uint64_t pairarcs(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pairarcs_sample(h, i, n, reach);
    return h;
}

void bench_pairarcs(void) {
    uint64_t start;
    start = now_ns();
    measure("pairarcs-8-reach-4", 64, start, pairarcs(8, 4), 0xeae0a7cf98029e8d);
    start = now_ns();
    measure("pairarcs-8-reach-5", 64, start, pairarcs(8, 5), 0xdb88fec68b249f5b);
    start = now_ns();
    measure("pairarcs-8-reach-6", 64, start, pairarcs(8, 6), 0xee4eafbb04d70cb1);
    start = now_ns();
    measure("pairarcs-8-reach-8", 64, start, pairarcs(8, 8), 0xc9127c2a6aaf8dcb);
    start = now_ns();
    measure("pairarcs-13-reach-4", 64, start, pairarcs(13, 4), 0x9899104de4b4a82b);
    start = now_ns();
    measure("pairarcs-13-reach-5", 64, start, pairarcs(13, 5), 0xe0f810a1add2b221);
    start = now_ns();
    measure("pairarcs-13-reach-6", 64, start, pairarcs(13, 6), 0xd4c7af7b3502cab7);
    start = now_ns();
    measure("pairarcs-13-reach-8", 64, start, pairarcs(13, 8), 0xca5296e08a991825);
    start = now_ns();
    measure("pairarcs-21-reach-4", 64, start, pairarcs(21, 4), 0x2bd6a26a14592213);
    start = now_ns();
    measure("pairarcs-21-reach-5", 64, start, pairarcs(21, 5), 0x5fa94bfee2d8265b);
    start = now_ns();
    measure("pairarcs-21-reach-6", 64, start, pairarcs(21, 6), 0xa78160efacc8bd7b);
    start = now_ns();
    measure("pairarcs-21-reach-8", 64, start, pairarcs(21, 8), 0x6b2dcc09c6e27351);
    start = now_ns();
    measure("pairarcs-32-reach-4", 64, start, pairarcs(32, 4), 0x99ad4014d9ffd197);
    start = now_ns();
    measure("pairarcs-32-reach-5", 64, start, pairarcs(32, 5), 0xef0c65d41fe78b29);
    start = now_ns();
    measure("pairarcs-32-reach-6", 64, start, pairarcs(32, 6), 0x39ad2b8417868799);
    start = now_ns();
    measure("pairarcs-32-reach-8", 64, start, pairarcs(32, 8), 0xeaf03ca9d7535329);
}
