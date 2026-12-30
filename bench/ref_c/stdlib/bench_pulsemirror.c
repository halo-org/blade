#define _POSIX_C_SOURCE 200809L
#include "pulsemirror.h"
#include "../timer.h"

static uint64_t pulsemirror(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsemirror_sample(h, i, n, level);
    return h;
}

void bench_pulsemirror(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsemirror-7-level-2", 64, start, pulsemirror(7, 2), 0x55d1eec75cf1a4f3);
    start = now_ns();
    measure("pulsemirror-7-level-5", 64, start, pulsemirror(7, 5), 0x883d72d26ba986e9);
    start = now_ns();
    measure("pulsemirror-7-level-9", 64, start, pulsemirror(7, 9), 0x2eb9a541b9cf235d);
    start = now_ns();
    measure("pulsemirror-7-level-14", 64, start, pulsemirror(7, 14), 0x365f6631afd47fd8);
    start = now_ns();
    measure("pulsemirror-13-level-2", 64, start, pulsemirror(13, 2), 0x21d1d1320d2b7420);
    start = now_ns();
    measure("pulsemirror-13-level-5", 64, start, pulsemirror(13, 5), 0xc73d2404c011f8d2);
    start = now_ns();
    measure("pulsemirror-13-level-9", 64, start, pulsemirror(13, 9), 0xb4566ca06dd2bcd3);
    start = now_ns();
    measure("pulsemirror-13-level-14", 64, start, pulsemirror(13, 14), 0xdacf309647fce8af);
    start = now_ns();
    measure("pulsemirror-20-level-2", 64, start, pulsemirror(20, 2), 0x6ef4505ce7bc9ae3);
    start = now_ns();
    measure("pulsemirror-20-level-5", 64, start, pulsemirror(20, 5), 0x4a781bb892de5667);
    start = now_ns();
    measure("pulsemirror-20-level-9", 64, start, pulsemirror(20, 9), 0x4f3d398cbfad3fd7);
    start = now_ns();
    measure("pulsemirror-20-level-14", 64, start, pulsemirror(20, 14), 0x1249d4210edf40ba);
    start = now_ns();
    measure("pulsemirror-32-level-2", 64, start, pulsemirror(32, 2), 0x710e794d7fe4832f);
    start = now_ns();
    measure("pulsemirror-32-level-5", 64, start, pulsemirror(32, 5), 0x421ae12011d519d9);
    start = now_ns();
    measure("pulsemirror-32-level-9", 64, start, pulsemirror(32, 9), 0xe96c05958aeb6e85);
    start = now_ns();
    measure("pulsemirror-32-level-14", 64, start, pulsemirror(32, 14), 0x2c59c578b797c2a1);
}
