#define _POSIX_C_SOURCE 200809L
#include "tradegain.h"
#include "../timer.h"

static uint64_t tradegain(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = tradegain_sample(h, i, n, reach);
    return h;
}

void bench_tradegain(void) {
    uint64_t start;
    start = now_ns();
    measure("tradegain-8-reach-4", 64, start, tradegain(8, 4), 0x8f2bb4a7c98ef44f);
    start = now_ns();
    measure("tradegain-8-reach-5", 64, start, tradegain(8, 5), 0xdf3b89569dacf96e);
    start = now_ns();
    measure("tradegain-8-reach-6", 64, start, tradegain(8, 6), 0x2e21196e54764824);
    start = now_ns();
    measure("tradegain-8-reach-8", 64, start, tradegain(8, 8), 0xdd51f0460b669b8a);
    start = now_ns();
    measure("tradegain-13-reach-4", 64, start, tradegain(13, 4), 0x8ef7c6535cf5cf37);
    start = now_ns();
    measure("tradegain-13-reach-5", 64, start, tradegain(13, 5), 0xe1568b1a009f1cdb);
    start = now_ns();
    measure("tradegain-13-reach-6", 64, start, tradegain(13, 6), 0xee6bb0189836cb79);
    start = now_ns();
    measure("tradegain-13-reach-8", 64, start, tradegain(13, 8), 0xfe6ef05f80bba2d4);
    start = now_ns();
    measure("tradegain-21-reach-4", 64, start, tradegain(21, 4), 0x65c8b8ebb7d1290e);
    start = now_ns();
    measure("tradegain-21-reach-5", 64, start, tradegain(21, 5), 0x0c5d227481806e36);
    start = now_ns();
    measure("tradegain-21-reach-6", 64, start, tradegain(21, 6), 0xf8061e8d6ce74f89);
    start = now_ns();
    measure("tradegain-21-reach-8", 64, start, tradegain(21, 8), 0x03640a3f955b4db8);
    start = now_ns();
    measure("tradegain-32-reach-4", 64, start, tradegain(32, 4), 0xf7e86453f8a30157);
    start = now_ns();
    measure("tradegain-32-reach-5", 64, start, tradegain(32, 5), 0xc195548fc6b14dc5);
    start = now_ns();
    measure("tradegain-32-reach-6", 64, start, tradegain(32, 6), 0x260591570b4fcd21);
    start = now_ns();
    measure("tradegain-32-reach-8", 64, start, tradegain(32, 8), 0xf3fa6769b308b684);
}
