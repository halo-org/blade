#define _POSIX_C_SOURCE 200809L
#include "duplex.h"
#include "../timer.h"

static uint64_t duplex(unsigned size, unsigned close) {
    uint64_t h = 1;
    for (unsigned seed = 0; seed < 256; ++seed) h = drive_duplex(h, seed, size, close);
    return h;
}

void bench_duplex(void) {
    uint64_t start;
    start = now_ns();
    measure("duplex-1-fin-a", 256, start, duplex(1, 0), 0xc1f9a9459a6ce21);
    start = now_ns();
    measure("duplex-1-fin-b", 256, start, duplex(1, 1), 0x64378086656878e5);
    start = now_ns();
    measure("duplex-1-rst-a", 256, start, duplex(1, 2), 0xcb3a3c04c653dcd);
    start = now_ns();
    measure("duplex-1-rst-b", 256, start, duplex(1, 3), 0xe13e2fc4f3750925);
    start = now_ns();
    measure("duplex-32-fin-a", 256, start, duplex(32, 0), 0x3b6cd37967bccb51);
    start = now_ns();
    measure("duplex-32-fin-b", 256, start, duplex(32, 1), 0xd95906ab64014811);
    start = now_ns();
    measure("duplex-32-rst-a", 256, start, duplex(32, 2), 0xf13cbfbc7fdc3071);
    start = now_ns();
    measure("duplex-32-rst-b", 256, start, duplex(32, 3), 0x2f8af83e12c960c9);
    start = now_ns();
    measure("duplex-33-fin-a", 256, start, duplex(33, 0), 0xa8607eb7a4e8bb81);
    start = now_ns();
    measure("duplex-33-fin-b", 256, start, duplex(33, 1), 0x79b8feeecee117e1);
    start = now_ns();
    measure("duplex-33-rst-a", 256, start, duplex(33, 2), 0xdfb97544b2a0b0e1);
    start = now_ns();
    measure("duplex-33-rst-b", 256, start, duplex(33, 3), 0x8c671ea8b4fa4f31);
    start = now_ns();
    measure("duplex-64-fin-a", 256, start, duplex(64, 0), 0xa7b2bd52fba93c3d);
    start = now_ns();
    measure("duplex-64-fin-b", 256, start, duplex(64, 1), 0x95f2e98f6ff16949);
    start = now_ns();
    measure("duplex-64-rst-a", 256, start, duplex(64, 2), 0xca2a72c945366425);
    start = now_ns();
    measure("duplex-64-rst-b", 256, start, duplex(64, 3), 0x989c22ffcbd34d15);
}
