#define _POSIX_C_SOURCE 200809L
#include "shorttags.h"
#include "../timer.h"

static uint64_t shorttags(unsigned n, unsigned kinds) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = shorttags_sample(h, i, n, kinds);
    return h;
}

void bench_shorttags(void) {
    uint64_t start;
    start = now_ns();
    measure("shorttags-3-kinds-1", 64, start, shorttags(3, 1), 0xca77703c544efcc1);
    start = now_ns();
    measure("shorttags-3-kinds-2", 64, start, shorttags(3, 2), 0xd9124ef0b6f86121);
    start = now_ns();
    measure("shorttags-3-kinds-5", 64, start, shorttags(3, 5), 0xf1d2bf79d415a92e);
    start = now_ns();
    measure("shorttags-3-kinds-17", 64, start, shorttags(3, 17), 0xcd8da4dcb19bbd34);
    start = now_ns();
    measure("shorttags-8-kinds-1", 64, start, shorttags(8, 1), 0x8473e857c1b0fb01);
    start = now_ns();
    measure("shorttags-8-kinds-2", 64, start, shorttags(8, 2), 0xd9e3a189b3a73517);
    start = now_ns();
    measure("shorttags-8-kinds-5", 64, start, shorttags(8, 5), 0x9a523494b41baf67);
    start = now_ns();
    measure("shorttags-8-kinds-17", 64, start, shorttags(8, 17), 0xfd61f9500ac0f178);
    start = now_ns();
    measure("shorttags-19-kinds-1", 64, start, shorttags(19, 1), 0xafad268a75ce2cc1);
    start = now_ns();
    measure("shorttags-19-kinds-2", 64, start, shorttags(19, 2), 0x08a2153997f16f9d);
    start = now_ns();
    measure("shorttags-19-kinds-5", 64, start, shorttags(19, 5), 0x434c480952483b5e);
    start = now_ns();
    measure("shorttags-19-kinds-17", 64, start, shorttags(19, 17), 0x0ecb2f1e1f9d88e1);
    start = now_ns();
    measure("shorttags-32-kinds-1", 64, start, shorttags(32, 1), 0x776eb13e0fff6101);
    start = now_ns();
    measure("shorttags-32-kinds-2", 64, start, shorttags(32, 2), 0xb43004426e72059f);
    start = now_ns();
    measure("shorttags-32-kinds-5", 64, start, shorttags(32, 5), 0x871cad264c0a1878);
    start = now_ns();
    measure("shorttags-32-kinds-17", 64, start, shorttags(32, 17), 0xa35310a39d0c9cc4);
}
