#define _POSIX_C_SOURCE 200809L
#include "pulsechains.h"
#include "../timer.h"

static uint64_t pulsechains(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsechains_sample(h, i, n, level);
    return h;
}

void bench_pulsechains(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsechains-7-level-2", 64, start, pulsechains(7, 2), 0xe1ea996a4544d0f0);
    start = now_ns();
    measure("pulsechains-7-level-5", 64, start, pulsechains(7, 5), 0x2030f8423db4b5b4);
    start = now_ns();
    measure("pulsechains-7-level-9", 64, start, pulsechains(7, 9), 0xc0203ec6791f42be);
    start = now_ns();
    measure("pulsechains-7-level-14", 64, start, pulsechains(7, 14), 0xd8ce7ed9cfb79164);
    start = now_ns();
    measure("pulsechains-13-level-2", 64, start, pulsechains(13, 2), 0xc7e49462b2fbd58b);
    start = now_ns();
    measure("pulsechains-13-level-5", 64, start, pulsechains(13, 5), 0xb053b8a82462280d);
    start = now_ns();
    measure("pulsechains-13-level-9", 64, start, pulsechains(13, 9), 0xa158630e1cacc69e);
    start = now_ns();
    measure("pulsechains-13-level-14", 64, start, pulsechains(13, 14), 0x4a48506fdea42594);
    start = now_ns();
    measure("pulsechains-20-level-2", 64, start, pulsechains(20, 2), 0x1aba88aac6b3da1c);
    start = now_ns();
    measure("pulsechains-20-level-5", 64, start, pulsechains(20, 5), 0xdde71fb81c548e25);
    start = now_ns();
    measure("pulsechains-20-level-9", 64, start, pulsechains(20, 9), 0x410b9504f167492a);
    start = now_ns();
    measure("pulsechains-20-level-14", 64, start, pulsechains(20, 14), 0xfcce54d1c2d7f055);
    start = now_ns();
    measure("pulsechains-32-level-2", 64, start, pulsechains(32, 2), 0x98b38472f45c53bd);
    start = now_ns();
    measure("pulsechains-32-level-5", 64, start, pulsechains(32, 5), 0xdd832fd4ed70db5f);
    start = now_ns();
    measure("pulsechains-32-level-9", 64, start, pulsechains(32, 9), 0xcb7db98d6b4947ff);
    start = now_ns();
    measure("pulsechains-32-level-14", 64, start, pulsechains(32, 14), 0x959d215498526009);
}
