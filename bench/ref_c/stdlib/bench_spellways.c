#define _POSIX_C_SOURCE 200809L
#include "spellways.h"
#include "../timer.h"

static uint64_t spellways(unsigned n, unsigned width) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = spellways_sample(h, i, n, width);
    return h;
}

void bench_spellways(void) {
    uint64_t start;
    start = now_ns();
    measure("spellways-5-width-1", 64, start, spellways(5, 1), 0x558dd47d584f3c2a);
    start = now_ns();
    measure("spellways-5-width-2", 64, start, spellways(5, 2), 0x9789187d79ad8c78);
    start = now_ns();
    measure("spellways-5-width-3", 64, start, spellways(5, 3), 0x90cd1973d28d4311);
    start = now_ns();
    measure("spellways-5-width-5", 64, start, spellways(5, 5), 0xf491fc601c11ce2f);
    start = now_ns();
    measure("spellways-9-width-1", 64, start, spellways(9, 1), 0xe1cef976d7757ce7);
    start = now_ns();
    measure("spellways-9-width-2", 64, start, spellways(9, 2), 0x4d8070dffb13c9f9);
    start = now_ns();
    measure("spellways-9-width-3", 64, start, spellways(9, 3), 0x6429f7ad38bd26ef);
    start = now_ns();
    measure("spellways-9-width-5", 64, start, spellways(9, 5), 0xd70106ec5ed845d5);
    start = now_ns();
    measure("spellways-14-width-1", 64, start, spellways(14, 1), 0xef6f9688ff48aff5);
    start = now_ns();
    measure("spellways-14-width-2", 64, start, spellways(14, 2), 0x633ee2d7531ac6a8);
    start = now_ns();
    measure("spellways-14-width-3", 64, start, spellways(14, 3), 0x3166d8a896f6d4b9);
    start = now_ns();
    measure("spellways-14-width-5", 64, start, spellways(14, 5), 0x464f410e36d7158f);
    start = now_ns();
    measure("spellways-20-width-1", 64, start, spellways(20, 1), 0x49a6c93b7e893bc4);
    start = now_ns();
    measure("spellways-20-width-2", 64, start, spellways(20, 2), 0xc5de37cd8ff8486c);
    start = now_ns();
    measure("spellways-20-width-3", 64, start, spellways(20, 3), 0xbbe382fbf9d22545);
    start = now_ns();
    measure("spellways-20-width-5", 64, start, spellways(20, 5), 0x9c2857287fb51151);
}
