#define _POSIX_C_SOURCE 200809L
#include "sxoffsets.h"
#include "../timer.h"

static uint64_t sxoffsets(unsigned width, unsigned extra) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i)
        h = sxoffsets_sample(h, i, width, extra);
    return h;
}

void bench_sxoffsets(void) {
    uint64_t start;
    start = now_ns();
    measure("sexp-3-room-0", 128, start, sxoffsets(3, 0), 0x52ac7f85fff08101);
    start = now_ns();
    measure("sexp-3-room-1", 128, start, sxoffsets(3, 1), 0x8d076c5572ab4401);
    start = now_ns();
    measure("sexp-3-room-2", 128, start, sxoffsets(3, 2), 0x16ca76d718fcdd01);
    start = now_ns();
    measure("sexp-3-room-3", 128, start, sxoffsets(3, 3), 0xcf6f1b662a0cda01);
    start = now_ns();
    measure("sexp-15-room-0", 128, start, sxoffsets(15, 0), 0x5761b6b6e777a501);
    start = now_ns();
    measure("sexp-15-room-1", 128, start, sxoffsets(15, 1), 0xf2676351146ffa01);
    start = now_ns();
    measure("sexp-15-room-2", 128, start, sxoffsets(15, 2), 0xc9db2577f522b801);
    start = now_ns();
    measure("sexp-15-room-3", 128, start, sxoffsets(15, 3), 0x285cddc3d58d1a01);
    start = now_ns();
    measure("sexp-31-room-0", 128, start, sxoffsets(31, 0), 0x30fee52c2f6e0d01);
    start = now_ns();
    measure("sexp-31-room-1", 128, start, sxoffsets(31, 1), 0x55c30a92cd7a401);
    start = now_ns();
    measure("sexp-31-room-2", 128, start, sxoffsets(31, 2), 0x9647a4bcc979c201);
    start = now_ns();
    measure("sexp-31-room-3", 128, start, sxoffsets(31, 3), 0x83bb065679f85801);
    start = now_ns();
    measure("sexp-63-room-0", 128, start, sxoffsets(63, 0), 0x2fc9ce570663cd01);
    start = now_ns();
    measure("sexp-63-room-1", 128, start, sxoffsets(63, 1), 0xb0817f0e2e284601);
    start = now_ns();
    measure("sexp-63-room-2", 128, start, sxoffsets(63, 2), 0x1c386f6da6cd0201);
    start = now_ns();
    measure("sexp-63-room-3", 128, start, sxoffsets(63, 3), 0xea8552a56ce35401);
}
