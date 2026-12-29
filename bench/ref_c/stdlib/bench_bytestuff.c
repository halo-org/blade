#define _POSIX_C_SOURCE 200809L
#include "bytestuff.h"
#include "../timer.h"

static uint64_t bytestuff(unsigned n, unsigned gap) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = bytestuff_sample(h, i, n, gap);
    return h;
}

void bench_bytestuff(void) {
    uint64_t start;
    start = now_ns();
    measure("stuff-15-gap-1", 64, start, bytestuff(15, 1), 0x933140c9d59c1001);
    start = now_ns();
    measure("stuff-15-gap-7", 64, start, bytestuff(15, 7), 0x2a94f6ec4da723cb);
    start = now_ns();
    measure("stuff-15-gap-31", 64, start, bytestuff(15, 31), 0x9748807cc56bf0f7);
    start = now_ns();
    measure("stuff-15-gap-256", 64, start, bytestuff(15, 256), 0xa46569c967155ae3);
    start = now_ns();
    measure("stuff-63-gap-1", 64, start, bytestuff(63, 1), 0xc9c5173f2b1e4001);
    start = now_ns();
    measure("stuff-63-gap-7", 64, start, bytestuff(63, 7), 0xf541fe7043d40dd3);
    start = now_ns();
    measure("stuff-63-gap-31", 64, start, bytestuff(63, 31), 0x44c3a07fc171e7f1);
    start = now_ns();
    measure("stuff-63-gap-256", 64, start, bytestuff(63, 256), 0x5633eb3c05db93d3);
    start = now_ns();
    measure("stuff-127-gap-1", 64, start, bytestuff(127, 1), 0x1d24443ae00c8001);
    start = now_ns();
    measure("stuff-127-gap-7", 64, start, bytestuff(127, 7), 0x73f2ca5afbd0bddd);
    start = now_ns();
    measure("stuff-127-gap-31", 64, start, bytestuff(127, 31), 0xea553b684bbb7799);
    start = now_ns();
    measure("stuff-127-gap-256", 64, start, bytestuff(127, 256), 0x7b161d6f9f2bdc83);
    start = now_ns();
    measure("stuff-253-gap-1", 64, start, bytestuff(253, 1), 0x579dcb94cdd80001);
    start = now_ns();
    measure("stuff-253-gap-7", 64, start, bytestuff(253, 7), 0x1476cad38f4663c9);
    start = now_ns();
    measure("stuff-253-gap-31", 64, start, bytestuff(253, 31), 0xb81332501632c4bf);
    start = now_ns();
    measure("stuff-253-gap-256", 64, start, bytestuff(253, 256), 0x894e4cddbb20d1e5);
}
