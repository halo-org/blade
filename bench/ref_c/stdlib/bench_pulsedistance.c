#define _POSIX_C_SOURCE 200809L
#include "pulsedistance.h"
#include "../timer.h"

static uint64_t pulsedistance(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsedistance_sample(h, i, n, level);
    return h;
}

void bench_pulsedistance(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsedistance-7-level-2", 64, start, pulsedistance(7, 2), 0x41e08b7b2f40cf8f);
    start = now_ns();
    measure("pulsedistance-7-level-5", 64, start, pulsedistance(7, 5), 0x863476e0684ba5f9);
    start = now_ns();
    measure("pulsedistance-7-level-9", 64, start, pulsedistance(7, 9), 0x98a4c93ec48d7e2a);
    start = now_ns();
    measure("pulsedistance-7-level-14", 64, start, pulsedistance(7, 14), 0x22f28dff41acebba);
    start = now_ns();
    measure("pulsedistance-13-level-2", 64, start, pulsedistance(13, 2), 0x7e2e9acec772168b);
    start = now_ns();
    measure("pulsedistance-13-level-5", 64, start, pulsedistance(13, 5), 0x4765cee5c99400e0);
    start = now_ns();
    measure("pulsedistance-13-level-9", 64, start, pulsedistance(13, 9), 0xcd88b06e3b3f6067);
    start = now_ns();
    measure("pulsedistance-13-level-14", 64, start, pulsedistance(13, 14), 0xe9390db0150bad21);
    start = now_ns();
    measure("pulsedistance-20-level-2", 64, start, pulsedistance(20, 2), 0xdfd383824ad15214);
    start = now_ns();
    measure("pulsedistance-20-level-5", 64, start, pulsedistance(20, 5), 0x7221db949ddead44);
    start = now_ns();
    measure("pulsedistance-20-level-9", 64, start, pulsedistance(20, 9), 0x265a4dd39948fc1b);
    start = now_ns();
    measure("pulsedistance-20-level-14", 64, start, pulsedistance(20, 14), 0x16b99d7a8144fda9);
    start = now_ns();
    measure("pulsedistance-32-level-2", 64, start, pulsedistance(32, 2), 0x996f0a26ba4b773e);
    start = now_ns();
    measure("pulsedistance-32-level-5", 64, start, pulsedistance(32, 5), 0xad2148186c5ad1ca);
    start = now_ns();
    measure("pulsedistance-32-level-9", 64, start, pulsedistance(32, 9), 0xfdd75f539d148c89);
    start = now_ns();
    measure("pulsedistance-32-level-14", 64, start, pulsedistance(32, 14), 0xba6feb15f0ab88ef);
}
