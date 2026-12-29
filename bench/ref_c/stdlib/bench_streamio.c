#define _POSIX_C_SOURCE 200809L
#include "streamio.h"
#include "../timer.h"

static uint64_t streamio(uint64_t x, uint64_t y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) h = streamio_sample(h, i, x, y);
    return h;
}

void bench_streamio(void) {
    uint64_t start;
    start = now_ns();
    measure("mem-1-fault-1", 128, start, streamio(1, 1), 0x838d7a317d1a9f62);
    start = now_ns();
    measure("mem-1-fault-2", 128, start, streamio(1, 2), 0x7a493dfd97227824);
    start = now_ns();
    measure("mem-1-fault-4", 128, start, streamio(1, 4), 0xb51f4535f9fa3cc0);
    start = now_ns();
    measure("mem-1-fault-7", 128, start, streamio(1, 7), 0xf8df6ca5e08ba7fa);
    start = now_ns();
    measure("mem-16-fault-1", 128, start, streamio(16, 1), 0xa1708c4702e344b7);
    start = now_ns();
    measure("mem-16-fault-2", 128, start, streamio(16, 2), 0xd0f8d016f77a12c9);
    start = now_ns();
    measure("mem-16-fault-4", 128, start, streamio(16, 4), 0xb3eab4a86c52ff5d);
    start = now_ns();
    measure("mem-16-fault-7", 128, start, streamio(16, 7), 0x648e1c84eb0b7e07);
    start = now_ns();
    measure("mem-64-fault-1", 128, start, streamio(64, 1), 0xf424ef35077ae31d);
    start = now_ns();
    measure("mem-64-fault-2", 128, start, streamio(64, 2), 0x420646f8c29ae5de);
    start = now_ns();
    measure("mem-64-fault-4", 128, start, streamio(64, 4), 0x0c64d505893b26e4);
    start = now_ns();
    measure("mem-64-fault-7", 128, start, streamio(64, 7), 0xc0a26bf3f60c08e7);
    start = now_ns();
    measure("mem-66-fault-1", 128, start, streamio(66, 1), 0xed696a46978cd505);
    start = now_ns();
    measure("mem-66-fault-2", 128, start, streamio(66, 2), 0xc6cadb655913fd36);
    start = now_ns();
    measure("mem-66-fault-4", 128, start, streamio(66, 4), 0x0e67b7b3b1d309c4);
    start = now_ns();
    measure("mem-66-fault-7", 128, start, streamio(66, 7), 0x90a81a5cc2d37117);
}
