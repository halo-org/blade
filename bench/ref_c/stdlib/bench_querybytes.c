#define _POSIX_C_SOURCE 200809L
#include "querybytes.h"
#include "../timer.h"

static uint64_t querybytes(uint64_t x, uint64_t y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) h = querybytes_sample(h, i, x, y);
    return h;
}

void bench_querybytes(void) {
    uint64_t start;
    start = now_ns();
    measure("percent-1-offset-0", 128, start, querybytes(1, 0), 0x8655f77388986251);
    start = now_ns();
    measure("percent-1-offset-1", 128, start, querybytes(1, 1), 0x3c5f144eb79b570d);
    start = now_ns();
    measure("percent-1-offset-7", 128, start, querybytes(1, 7), 0x681aa00267169115);
    start = now_ns();
    measure("percent-1-offset-15", 128, start, querybytes(1, 15), 0xb4426fed59841da5);
    start = now_ns();
    measure("percent-8-offset-0", 128, start, querybytes(8, 0), 0xcd5f78d412f1d78f);
    start = now_ns();
    measure("percent-8-offset-1", 128, start, querybytes(8, 1), 0xbe5d625c4d823501);
    start = now_ns();
    measure("percent-8-offset-7", 128, start, querybytes(8, 7), 0x03bf4e533529d3b9);
    start = now_ns();
    measure("percent-8-offset-15", 128, start, querybytes(8, 15), 0x875d483c7d8e54e9);
    start = now_ns();
    measure("percent-16-offset-0", 128, start, querybytes(16, 0), 0xeddb8fb595af2ffc);
    start = now_ns();
    measure("percent-16-offset-1", 128, start, querybytes(16, 1), 0xe275ca41e146a2f2);
    start = now_ns();
    measure("percent-16-offset-7", 128, start, querybytes(16, 7), 0x61c8cf3c698a91fe);
    start = now_ns();
    measure("percent-16-offset-15", 128, start, querybytes(16, 15), 0xb05872e34a4a0c5e);
    start = now_ns();
    measure("percent-31-offset-0", 128, start, querybytes(31, 0), 0xadc65014a00f71ce);
    start = now_ns();
    measure("percent-31-offset-1", 128, start, querybytes(31, 1), 0x52bffdbd6b1ad946);
    start = now_ns();
    measure("percent-31-offset-7", 128, start, querybytes(31, 7), 0xbeb0ecda04f35f2e);
    start = now_ns();
    measure("percent-31-offset-15", 128, start, querybytes(31, 15), 0xb1f1b746387aabee);
}
