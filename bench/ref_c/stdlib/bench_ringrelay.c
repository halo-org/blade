#define _POSIX_C_SOURCE 200809L
#include "ringrelay.h"
#include "../timer.h"

static uint64_t ringrelay(unsigned up, unsigned down) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = ringrelay_sample(h, i, up, down);
    return h;
}

void bench_ringrelay(void) {
    uint64_t start;
    start = now_ns();
    measure("relay-up-11-down-1", 64, start, ringrelay(11, 1), 0x7a0be05d03284878);
    start = now_ns();
    measure("relay-up-11-down-7", 64, start, ringrelay(11, 7), 0x159bb43cb88d8425);
    start = now_ns();
    measure("relay-up-11-down-16", 64, start, ringrelay(11, 16), 0x8b3822606ceabcf2);
    start = now_ns();
    measure("relay-up-11-down-33", 64, start, ringrelay(11, 33), 0x31fa8bf009e05a5b);
    start = now_ns();
    measure("relay-up-15-down-1", 64, start, ringrelay(15, 1), 0x69f478a72303fc77);
    start = now_ns();
    measure("relay-up-15-down-7", 64, start, ringrelay(15, 7), 0xa1f3821bbf377d62);
    start = now_ns();
    measure("relay-up-15-down-16", 64, start, ringrelay(15, 16), 0xd18a05abc429a46);
    start = now_ns();
    measure("relay-up-15-down-33", 64, start, ringrelay(15, 33), 0x28e2ca26fa14c995);
    start = now_ns();
    measure("relay-up-32-down-1", 64, start, ringrelay(32, 1), 0x9f78a802f9489c99);
    start = now_ns();
    measure("relay-up-32-down-7", 64, start, ringrelay(32, 7), 0x667d266f21e95081);
    start = now_ns();
    measure("relay-up-32-down-16", 64, start, ringrelay(32, 16), 0xd417479202c56472);
    start = now_ns();
    measure("relay-up-32-down-33", 64, start, ringrelay(32, 33), 0xfe6bd50d6a97cd0a);
    start = now_ns();
    measure("relay-up-63-down-1", 64, start, ringrelay(63, 1), 0xc95a93e7c0f8074);
    start = now_ns();
    measure("relay-up-63-down-7", 64, start, ringrelay(63, 7), 0x742e36b478ad3b3f);
    start = now_ns();
    measure("relay-up-63-down-16", 64, start, ringrelay(63, 16), 0xde712f033ce71041);
    start = now_ns();
    measure("relay-up-63-down-33", 64, start, ringrelay(63, 33), 0x91bbb187c3a10315);
}
