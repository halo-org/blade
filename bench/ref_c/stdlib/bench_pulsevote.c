#define _POSIX_C_SOURCE 200809L
#include "pulsevote.h"
#include "../timer.h"

static uint64_t pulsevote(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsevote_sample(h, i, n, level);
    return h;
}

void bench_pulsevote(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsevote-7-level-2", 64, start, pulsevote(7, 2), 0x28929562aa091a77);
    start = now_ns();
    measure("pulsevote-7-level-5", 64, start, pulsevote(7, 5), 0x7eb25dfbdddf9a48);
    start = now_ns();
    measure("pulsevote-7-level-9", 64, start, pulsevote(7, 9), 0x83930b862c99962c);
    start = now_ns();
    measure("pulsevote-7-level-14", 64, start, pulsevote(7, 14), 0xa451fd9d4cad3eff);
    start = now_ns();
    measure("pulsevote-13-level-2", 64, start, pulsevote(13, 2), 0x2224f98b65111c48);
    start = now_ns();
    measure("pulsevote-13-level-5", 64, start, pulsevote(13, 5), 0xf27d5eba47d815ee);
    start = now_ns();
    measure("pulsevote-13-level-9", 64, start, pulsevote(13, 9), 0xacb81f5ee5a5b21c);
    start = now_ns();
    measure("pulsevote-13-level-14", 64, start, pulsevote(13, 14), 0x6bafc0878530e108);
    start = now_ns();
    measure("pulsevote-20-level-2", 64, start, pulsevote(20, 2), 0x5f368715247a535c);
    start = now_ns();
    measure("pulsevote-20-level-5", 64, start, pulsevote(20, 5), 0x117486e017bc28f9);
    start = now_ns();
    measure("pulsevote-20-level-9", 64, start, pulsevote(20, 9), 0xb46fac76571b5b92);
    start = now_ns();
    measure("pulsevote-20-level-14", 64, start, pulsevote(20, 14), 0x60a4826f4a8c2cb3);
    start = now_ns();
    measure("pulsevote-32-level-2", 64, start, pulsevote(32, 2), 0xaaa01f53c9d7a267);
    start = now_ns();
    measure("pulsevote-32-level-5", 64, start, pulsevote(32, 5), 0xa12c8870e2da2494);
    start = now_ns();
    measure("pulsevote-32-level-9", 64, start, pulsevote(32, 9), 0xa840650ca62d3666);
    start = now_ns();
    measure("pulsevote-32-level-14", 64, start, pulsevote(32, 14), 0x8e7daf6dea305c94);
}
