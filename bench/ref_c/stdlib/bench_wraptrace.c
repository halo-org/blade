#define _POSIX_C_SOURCE 200809L
#include "wraptrace.h"
#include "../timer.h"

static uint64_t wraptrace(uint64_t x, uint64_t y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) h = wraptrace_sample(h, i, x, y);
    return h;
}

void bench_wraptrace(void) {
    uint64_t start;
    start = now_ns();
    measure("trace-0-clean", 128, start, wraptrace(0, 0), 0xb2d172788e9b38dd);
    start = now_ns();
    measure("trace-0-body", 128, start, wraptrace(0, 1), 0x1f5e1699a1db1b99);
    start = now_ns();
    measure("trace-0-length", 128, start, wraptrace(0, 2), 0xcc77daf47fd9677d);
    start = now_ns();
    measure("trace-0-seq", 128, start, wraptrace(0, 3), 0xb7ad269db32b7709);
    start = now_ns();
    measure("trace-1-clean", 128, start, wraptrace(1, 0), 0xa52eb218d51d32ac);
    start = now_ns();
    measure("trace-1-body", 128, start, wraptrace(1, 1), 0xa5c1dad12769cf84);
    start = now_ns();
    measure("trace-1-length", 128, start, wraptrace(1, 2), 0xd41bad32cc25c5e1);
    start = now_ns();
    measure("trace-1-seq", 128, start, wraptrace(1, 3), 0xaed0792acabcaaa6);
    start = now_ns();
    measure("trace-17-clean", 128, start, wraptrace(17, 0), 0xf919065007bab20f);
    start = now_ns();
    measure("trace-17-body", 128, start, wraptrace(17, 1), 0x591a869c418ff497);
    start = now_ns();
    measure("trace-17-length", 128, start, wraptrace(17, 2), 0xe169b1ffd95ca363);
    start = now_ns();
    measure("trace-17-seq", 128, start, wraptrace(17, 3), 0xdfa8ca7bd7e9288d);
    start = now_ns();
    measure("trace-32-clean", 128, start, wraptrace(32, 0), 0x32445b438b3bccaa);
    start = now_ns();
    measure("trace-32-body", 128, start, wraptrace(32, 1), 0xe29062c741e9b112);
    start = now_ns();
    measure("trace-32-length", 128, start, wraptrace(32, 2), 0xc19c6a86b2928360);
    start = now_ns();
    measure("trace-32-seq", 128, start, wraptrace(32, 3), 0x7be701528a5bb353);
}
