#define _POSIX_C_SOURCE 200809L
#include "onebreak.h"
#include "../timer.h"

static uint64_t onebreak(unsigned n, unsigned density) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = onebreak_sample(h, i, n, density);
    return h;
}

void bench_onebreak(void) {
    uint64_t start;
    start = now_ns();
    measure("onebreak-8-density-1", 64, start, onebreak(8, 1), 0x4b4be6328d44d770);
    start = now_ns();
    measure("onebreak-8-density-6", 64, start, onebreak(8, 6), 0x4ad1a24beeb72653);
    start = now_ns();
    measure("onebreak-8-density-10", 64, start, onebreak(8, 10), 0x580f7364063186f4);
    start = now_ns();
    measure("onebreak-8-density-15", 64, start, onebreak(8, 15), 0x6712c1a577207870);
    start = now_ns();
    measure("onebreak-21-density-1", 64, start, onebreak(21, 1), 0x375c62fe03a8a5c6);
    start = now_ns();
    measure("onebreak-21-density-6", 64, start, onebreak(21, 6), 0x0e319110b0f6283a);
    start = now_ns();
    measure("onebreak-21-density-10", 64, start, onebreak(21, 10), 0x1713404d60b191d0);
    start = now_ns();
    measure("onebreak-21-density-15", 64, start, onebreak(21, 15), 0xf62f333f2a1751f5);
    start = now_ns();
    measure("onebreak-43-density-1", 64, start, onebreak(43, 1), 0xabb7638efcceca26);
    start = now_ns();
    measure("onebreak-43-density-6", 64, start, onebreak(43, 6), 0x7e5f51082f098de7);
    start = now_ns();
    measure("onebreak-43-density-10", 64, start, onebreak(43, 10), 0xbba9384e6652c282);
    start = now_ns();
    measure("onebreak-43-density-15", 64, start, onebreak(43, 15), 0xbc55089747edc6c7);
    start = now_ns();
    measure("onebreak-64-density-1", 64, start, onebreak(64, 1), 0x224260343af9f436);
    start = now_ns();
    measure("onebreak-64-density-6", 64, start, onebreak(64, 6), 0x73bfe4467cf70517);
    start = now_ns();
    measure("onebreak-64-density-10", 64, start, onebreak(64, 10), 0xbbeb006e60c9754e);
    start = now_ns();
    measure("onebreak-64-density-15", 64, start, onebreak(64, 15), 0x70e66660b4c3b887);
}
