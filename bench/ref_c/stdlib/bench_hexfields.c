#define _POSIX_C_SOURCE 200809L
#include "hexfields.h"
#include "../timer.h"

static uint64_t hexfields(unsigned n, unsigned mark) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 96; ++i)
        h = hexfields_sample(h, i, n, mark);
    return h;
}

void bench_hexfields(void) {
    uint64_t start;
    start = now_ns();
    measure("hexfield-1-byte-0", 96, start, hexfields(1, 0), 0xadd37794a9a75e01);
    start = now_ns();
    measure("hexfield-1-byte-58", 96, start, hexfields(1, 58), 0x12424b23f48ce41);
    start = now_ns();
    measure("hexfield-1-byte-70", 96, start, hexfields(1, 70), 0x2c7353f36961be01);
    start = now_ns();
    measure("hexfield-1-byte-103", 96, start, hexfields(1, 103), 0x21dcd7a9b13d0d61);
    start = now_ns();
    measure("hexfield-8-byte-0", 96, start, hexfields(8, 0), 0x9a413295730bdc61);
    start = now_ns();
    measure("hexfield-8-byte-58", 96, start, hexfields(8, 58), 0xb98d20c6d31f1549);
    start = now_ns();
    measure("hexfield-8-byte-70", 96, start, hexfields(8, 70), 0x47595c0d8bd2a419);
    start = now_ns();
    measure("hexfield-8-byte-103", 96, start, hexfields(8, 103), 0x94bd55b82a896f21);
    start = now_ns();
    measure("hexfield-16-byte-0", 96, start, hexfields(16, 0), 0xf5092563b7bb9091);
    start = now_ns();
    measure("hexfield-16-byte-58", 96, start, hexfields(16, 58), 0xe54275daa04e0629);
    start = now_ns();
    measure("hexfield-16-byte-70", 96, start, hexfields(16, 70), 0x86a6895a7b3502e9);
    start = now_ns();
    measure("hexfield-16-byte-103", 96, start, hexfields(16, 103), 0x8aa8b3d50eaff831);
    start = now_ns();
    measure("hexfield-17-byte-0", 96, start, hexfields(17, 0), 0xe1c6858a0dd4f525);
    start = now_ns();
    measure("hexfield-17-byte-58", 96, start, hexfields(17, 58), 0x25938246fc5462cd);
    start = now_ns();
    measure("hexfield-17-byte-70", 96, start, hexfields(17, 70), 0x7a562864aea99566);
    start = now_ns();
    measure("hexfield-17-byte-103", 96, start, hexfields(17, 103), 0x8e3620108e365ed7);
}
