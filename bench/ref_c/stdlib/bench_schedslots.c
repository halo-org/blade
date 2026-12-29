#define _POSIX_C_SOURCE 200809L
#include "schedslots.h"
#include "../timer.h"

static uint64_t schedslots(unsigned people, unsigned width) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = schedslots_sample(h, i, people, width);
    return h;
}

void bench_schedslots(void) {
    uint64_t start;
    start = now_ns();
    measure("slot-1-need-1", 64, start, schedslots(1, 1), 0x772ae2d379cddef1);
    start = now_ns();
    measure("slot-1-need-3", 64, start, schedslots(1, 3), 0xc33d4b2d8b5b4052);
    start = now_ns();
    measure("slot-1-need-8", 64, start, schedslots(1, 8), 0x546e86799c563d73);
    start = now_ns();
    measure("slot-1-need-13", 64, start, schedslots(1, 13), 0x62913015642a3d8a);
    start = now_ns();
    measure("slot-3-need-1", 64, start, schedslots(3, 1), 0xb20a383a38685824);
    start = now_ns();
    measure("slot-3-need-3", 64, start, schedslots(3, 3), 0x7a53850b9153520);
    start = now_ns();
    measure("slot-3-need-8", 64, start, schedslots(3, 8), 0x82c9f182bd34b486);
    start = now_ns();
    measure("slot-3-need-13", 64, start, schedslots(3, 13), 0x544bf7cdef50d7de);
    start = now_ns();
    measure("slot-7-need-1", 64, start, schedslots(7, 1), 0xa852d572592f9860);
    start = now_ns();
    measure("slot-7-need-3", 64, start, schedslots(7, 3), 0x512103755980180a);
    start = now_ns();
    measure("slot-7-need-8", 64, start, schedslots(7, 8), 0x58cce1efe0f07463);
    start = now_ns();
    measure("slot-7-need-13", 64, start, schedslots(7, 13), 0x89639dd78ddd75e7);
    start = now_ns();
    measure("slot-13-need-1", 64, start, schedslots(13, 1), 0x4219e758033837d);
    start = now_ns();
    measure("slot-13-need-3", 64, start, schedslots(13, 3), 0xb0a084cd8a173caf);
    start = now_ns();
    measure("slot-13-need-8", 64, start, schedslots(13, 8), 0xfc6fd15c497e83e9);
    start = now_ns();
    measure("slot-13-need-13", 64, start, schedslots(13, 13), 0x23702900f26d484b);
}
