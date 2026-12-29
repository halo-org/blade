#define _POSIX_C_SOURCE 200809L
#include "signedcuts.h"
#include "../timer.h"

static uint64_t signedcuts(unsigned digits, unsigned mode) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 96; ++i)
        h = signedcuts_sample(h, i, digits, mode);
    return h;
}

void bench_signedcuts(void) {
    uint64_t start;
    start = now_ns();
    measure("dec-cut-1-pos", 96, start, signedcuts(1, 0), 0x8a57d959a340421);
    start = now_ns();
    measure("dec-cut-1-neg", 96, start, signedcuts(1, 1), 0xcf489ec1fa136369);
    start = now_ns();
    measure("dec-cut-1-zero", 96, start, signedcuts(1, 2), 0xc7e9c561ad9cf801);
    start = now_ns();
    measure("dec-cut-1-plus", 96, start, signedcuts(1, 3), 0xeb93f60053d5abc9);
    start = now_ns();
    measure("dec-cut-18-pos", 96, start, signedcuts(18, 0), 0x76384a357c1b2c8d);
    start = now_ns();
    measure("dec-cut-18-neg", 96, start, signedcuts(18, 1), 0xf7f39e60bac4a79d);
    start = now_ns();
    measure("dec-cut-18-zero", 96, start, signedcuts(18, 2), 0x798f1d6297322c39);
    start = now_ns();
    measure("dec-cut-18-plus", 96, start, signedcuts(18, 3), 0x3a8d5fed5fe71425);
    start = now_ns();
    measure("dec-cut-19-pos", 96, start, signedcuts(19, 0), 0xc4e418d3134a315d);
    start = now_ns();
    measure("dec-cut-19-neg", 96, start, signedcuts(19, 1), 0x713ccd2ccdbe3828);
    start = now_ns();
    measure("dec-cut-19-zero", 96, start, signedcuts(19, 2), 0xcdf8790b7059f33d);
    start = now_ns();
    measure("dec-cut-19-plus", 96, start, signedcuts(19, 3), 0xfa645ea6f4f8c35d);
    start = now_ns();
    measure("dec-cut-20-pos", 96, start, signedcuts(20, 0), 0x8ec12e3976945c81);
    start = now_ns();
    measure("dec-cut-20-neg", 96, start, signedcuts(20, 1), 0x1b89c8072ad65181);
    start = now_ns();
    measure("dec-cut-20-zero", 96, start, signedcuts(20, 2), 0xf65b76d9e0c90d81);
    start = now_ns();
    measure("dec-cut-20-plus", 96, start, signedcuts(20, 3), 0x93623dccbdeedc1);
}
