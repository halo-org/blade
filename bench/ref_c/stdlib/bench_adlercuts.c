#define _POSIX_C_SOURCE 200809L
#include "adlercuts.h"
#include "../timer.h"

static uint64_t adlercuts(unsigned initial, unsigned cut) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 32; ++i)
        h = adlercuts_sample(h, i, initial, cut);
    return h;
}

void bench_adlercuts(void) {
    uint64_t start;
    start = now_ns();
    measure("adler-zero-2047", 32, start, adlercuts(0, 2047), 0x41bcb172aec01201);
    start = now_ns();
    measure("adler-zero-2048", 32, start, adlercuts(0, 2048), 0xf08f8f74097988c1);
    start = now_ns();
    measure("adler-zero-2049", 32, start, adlercuts(0, 2049), 0x4284593614db0981);
    start = now_ns();
    measure("adler-zero-4095", 32, start, adlercuts(0, 4095), 0xd2a67fe6f1bb03c1);
    start = now_ns();
    measure("adler-one-2047", 32, start, adlercuts(1, 2047), 0x3e4e23e9b998ce21);
    start = now_ns();
    measure("adler-one-2048", 32, start, adlercuts(1, 2048), 0xca33338a0a17a2e1);
    start = now_ns();
    measure("adler-one-2049", 32, start, adlercuts(1, 2049), 0x8c13751147381341);
    start = now_ns();
    measure("adler-one-4095", 32, start, adlercuts(1, 4095), 0x6b318d632c3827a1);
    start = now_ns();
    measure("adler-half-2047", 32, start, adlercuts(0x8000fff0, 2047), 0xe35561b6716dfc21);
    start = now_ns();
    measure("adler-half-2048", 32, start, adlercuts(0x8000fff0, 2048), 0x8f3e8c4485118f61);
    start = now_ns();
    measure("adler-half-2049", 32, start, adlercuts(0x8000fff0, 2049), 0xdc7c014829854201);
    start = now_ns();
    measure("adler-half-4095", 32, start, adlercuts(0x8000fff0, 4095), 0x67835daa61771a21);
    start = now_ns();
    measure("adler-max-2047", 32, start, adlercuts(0xffffffff, 2047), 0x441b9b0ba32e8581);
    start = now_ns();
    measure("adler-max-2048", 32, start, adlercuts(0xffffffff, 2048), 0x659c40e5cf538f01);
    start = now_ns();
    measure("adler-max-2049", 32, start, adlercuts(0xffffffff, 2049), 0xbc6c50077134f441);
    start = now_ns();
    measure("adler-max-4095", 32, start, adlercuts(0xffffffff, 4095), 0x2a83cea2d5b32a01);
}
