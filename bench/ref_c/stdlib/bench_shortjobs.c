#define _POSIX_C_SOURCE 200809L
#include "shortjobs.h"
#include "../timer.h"

static uint64_t shortjobs(unsigned n, unsigned spread) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = shortjobs_sample(h, i, n, spread);
    return h;
}

void bench_shortjobs(void) {
    uint64_t start;
    start = now_ns();
    measure("shortjobs-4-spread-1", 64, start, shortjobs(4, 1), 0xd73ece6b615de789);
    start = now_ns();
    measure("shortjobs-4-spread-7", 64, start, shortjobs(4, 7), 0xe3bd2375d9d5c4fb);
    start = now_ns();
    measure("shortjobs-4-spread-26", 64, start, shortjobs(4, 26), 0x29e5bbe1187de357);
    start = now_ns();
    measure("shortjobs-4-spread-127", 64, start, shortjobs(4, 127), 0x8a3224a6fa0a6c6f);
    start = now_ns();
    measure("shortjobs-9-spread-1", 64, start, shortjobs(9, 1), 0x88ea6c361a9ef3d5);
    start = now_ns();
    measure("shortjobs-9-spread-7", 64, start, shortjobs(9, 7), 0xdea70dc00d1a7007);
    start = now_ns();
    measure("shortjobs-9-spread-26", 64, start, shortjobs(9, 26), 0xf79b5db5b7b802e3);
    start = now_ns();
    measure("shortjobs-9-spread-127", 64, start, shortjobs(9, 127), 0x9def7f5c8f2bba45);
    start = now_ns();
    measure("shortjobs-18-spread-1", 64, start, shortjobs(18, 1), 0xfd9cee9c6521d8d1);
    start = now_ns();
    measure("shortjobs-18-spread-7", 64, start, shortjobs(18, 7), 0xfa7b91e8e610f041);
    start = now_ns();
    measure("shortjobs-18-spread-26", 64, start, shortjobs(18, 26), 0xb69b709f2bee7a63);
    start = now_ns();
    measure("shortjobs-18-spread-127", 64, start, shortjobs(18, 127), 0x53464c7a6ba70cc3);
    start = now_ns();
    measure("shortjobs-33-spread-1", 64, start, shortjobs(33, 1), 0x605aa4c629af6587);
    start = now_ns();
    measure("shortjobs-33-spread-7", 64, start, shortjobs(33, 7), 0x4dab20c72ec776a9);
    start = now_ns();
    measure("shortjobs-33-spread-26", 64, start, shortjobs(33, 26), 0x958afa23208bcce9);
    start = now_ns();
    measure("shortjobs-33-spread-127", 64, start, shortjobs(33, 127), 0x79e82f50f19ef8a5);
}
