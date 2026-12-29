#define _POSIX_C_SOURCE 200809L
#include "argviews.h"
#include "../timer.h"

static uint64_t argviews(unsigned n, unsigned count) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = argviews_sample(h, i, n, count);
    return h;
}

void bench_argviews(void) {
    uint64_t start;
    start = now_ns();
    measure("arg-2-count-2", 64, start, argviews(2, 2), 0x22d9de156c301731);
    start = now_ns();
    measure("arg-2-count-3", 64, start, argviews(2, 3), 0x18dc6df088f97438);
    start = now_ns();
    measure("arg-2-count-4", 64, start, argviews(2, 4), 0x6727aa5eeefb2397);
    start = now_ns();
    measure("arg-2-count-5", 64, start, argviews(2, 5), 0xdcb0e25bd13afd5e);
    start = now_ns();
    measure("arg-31-count-2", 64, start, argviews(31, 2), 0x4220916deed669e2);
    start = now_ns();
    measure("arg-31-count-3", 64, start, argviews(31, 3), 0x461e0f3e52ce21e5);
    start = now_ns();
    measure("arg-31-count-4", 64, start, argviews(31, 4), 0x7a8ca4b89ccf63c9);
    start = now_ns();
    measure("arg-31-count-5", 64, start, argviews(31, 5), 0xe758ac8e199db45d);
    start = now_ns();
    measure("arg-64-count-2", 64, start, argviews(64, 2), 0x8de7aa809fc462fb);
    start = now_ns();
    measure("arg-64-count-3", 64, start, argviews(64, 3), 0x918192877414f485);
    start = now_ns();
    measure("arg-64-count-4", 64, start, argviews(64, 4), 0x6f892ca2886e62aa);
    start = now_ns();
    measure("arg-64-count-5", 64, start, argviews(64, 5), 0xa36063969708af68);
    start = now_ns();
    measure("arg-129-count-2", 64, start, argviews(129, 2), 0x260ba087874bb6e8);
    start = now_ns();
    measure("arg-129-count-3", 64, start, argviews(129, 3), 0xb34e44568d4efcde);
    start = now_ns();
    measure("arg-129-count-4", 64, start, argviews(129, 4), 0x128e902c713c4e42);
    start = now_ns();
    measure("arg-129-count-5", 64, start, argviews(129, 5), 0x135543f90d5892ab);
}
