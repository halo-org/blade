#define _POSIX_C_SOURCE 200809L
#include "spinloads.h"
#include "../timer.h"

static uint64_t spinloads(unsigned n, unsigned width) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = spinloads_sample(h, i, n, width);
    return h;
}

void bench_spinloads(void) {
    uint64_t start;
    start = now_ns();
    measure("spinloads-9-width-2", 64, start, spinloads(9, 2), 0xfee8b4a7b3494b72);
    start = now_ns();
    measure("spinloads-9-width-5", 64, start, spinloads(9, 5), 0x177aa3d7d3d6b754);
    start = now_ns();
    measure("spinloads-9-width-9", 64, start, spinloads(9, 9), 0xfd47eadc0f9a7761);
    start = now_ns();
    measure("spinloads-9-width-17", 64, start, spinloads(9, 17), 0xf0a7ebdc03e1e36d);
    start = now_ns();
    measure("spinloads-16-width-2", 64, start, spinloads(16, 2), 0x06b18570e204c45c);
    start = now_ns();
    measure("spinloads-16-width-5", 64, start, spinloads(16, 5), 0x89fababcefff3ffc);
    start = now_ns();
    measure("spinloads-16-width-9", 64, start, spinloads(16, 9), 0x2c9fc2214b3a9171);
    start = now_ns();
    measure("spinloads-16-width-17", 64, start, spinloads(16, 17), 0x785f7847b4cc8058);
    start = now_ns();
    measure("spinloads-31-width-2", 64, start, spinloads(31, 2), 0xe735f1ba381a7d0a);
    start = now_ns();
    measure("spinloads-31-width-5", 64, start, spinloads(31, 5), 0xa9e16c90d565d9cd);
    start = now_ns();
    measure("spinloads-31-width-9", 64, start, spinloads(31, 9), 0xfdd4742493bf8eed);
    start = now_ns();
    measure("spinloads-31-width-17", 64, start, spinloads(31, 17), 0x2f6069c89a67e36c);
    start = now_ns();
    measure("spinloads-64-width-2", 64, start, spinloads(64, 2), 0x7ecf5a7322cc346b);
    start = now_ns();
    measure("spinloads-64-width-5", 64, start, spinloads(64, 5), 0xb135aadcab11c917);
    start = now_ns();
    measure("spinloads-64-width-9", 64, start, spinloads(64, 9), 0x2088d050db3b9ee3);
    start = now_ns();
    measure("spinloads-64-width-17", 64, start, spinloads(64, 17), 0x554e986450b5adc3);
}
