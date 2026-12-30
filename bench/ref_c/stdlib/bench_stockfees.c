#define _POSIX_C_SOURCE 200809L
#include "stockfees.h"
#include "../timer.h"

static uint64_t stockfees(unsigned n, unsigned fee) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = stockfees_sample(h, i, n, fee);
    return h;
}

void bench_stockfees(void) {
    uint64_t start;
    start = now_ns();
    measure("stockfees-6-fee-0", 64, start, stockfees(6, 0), 0xf73273e4aaab64e2);
    start = now_ns();
    measure("stockfees-6-fee-2", 64, start, stockfees(6, 2), 0x9223934a005173ab);
    start = now_ns();
    measure("stockfees-6-fee-7", 64, start, stockfees(6, 7), 0x42f831894b60239a);
    start = now_ns();
    measure("stockfees-6-fee-19", 64, start, stockfees(6, 19), 0x2d36262f143ec3d4);
    start = now_ns();
    measure("stockfees-17-fee-0", 64, start, stockfees(17, 0), 0x743674ab48ab910b);
    start = now_ns();
    measure("stockfees-17-fee-2", 64, start, stockfees(17, 2), 0x88d78863ba20d1c0);
    start = now_ns();
    measure("stockfees-17-fee-7", 64, start, stockfees(17, 7), 0xe903f69189a90741);
    start = now_ns();
    measure("stockfees-17-fee-19", 64, start, stockfees(17, 19), 0x1414c4601c2170f0);
    start = now_ns();
    measure("stockfees-38-fee-0", 64, start, stockfees(38, 0), 0xdb932b985a012ea0);
    start = now_ns();
    measure("stockfees-38-fee-2", 64, start, stockfees(38, 2), 0x3962ab439bf89bce);
    start = now_ns();
    measure("stockfees-38-fee-7", 64, start, stockfees(38, 7), 0xeebb94b03075ab8b);
    start = now_ns();
    measure("stockfees-38-fee-19", 64, start, stockfees(38, 19), 0x52aac064acc76be9);
    start = now_ns();
    measure("stockfees-64-fee-0", 64, start, stockfees(64, 0), 0xdf0d84bcd978b787);
    start = now_ns();
    measure("stockfees-64-fee-2", 64, start, stockfees(64, 2), 0x04e003377ec0930a);
    start = now_ns();
    measure("stockfees-64-fee-7", 64, start, stockfees(64, 7), 0x50311eba74d930d7);
    start = now_ns();
    measure("stockfees-64-fee-19", 64, start, stockfees(64, 19), 0x33282bec66a2926b);
}
