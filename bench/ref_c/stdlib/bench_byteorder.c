#define _POSIX_C_SOURCE 200809L
#include "byteorder.h"
#include "../timer.h"

static uint64_t byteorder(unsigned n, unsigned mask) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i)
        h = byteorder_sample(h, i, n, mask);
    return h;
}

void bench_byteorder(void) {
    uint64_t start;
    start = now_ns();
    measure("bytecmp-7-xor-0", 128, start, byteorder(7, 0), 0x9d97593ba9520001);
    start = now_ns();
    measure("bytecmp-7-xor-1", 128, start, byteorder(7, 1), 0x552decc95b4d8b29);
    start = now_ns();
    measure("bytecmp-7-xor-128", 128, start, byteorder(7, 128), 0x6aa409a3527b2fe7);
    start = now_ns();
    measure("bytecmp-7-xor-255", 128, start, byteorder(7, 255), 0x92c2d3d8d4ab1f31);
    start = now_ns();
    measure("bytecmp-16-xor-0", 128, start, byteorder(16, 0), 0x4a576836f66ebd01);
    start = now_ns();
    measure("bytecmp-16-xor-1", 128, start, byteorder(16, 1), 0xf3bccaefb37397c1);
    start = now_ns();
    measure("bytecmp-16-xor-128", 128, start, byteorder(16, 128), 0x3c64429b6b682501);
    start = now_ns();
    measure("bytecmp-16-xor-255", 128, start, byteorder(16, 255), 0x2b22f967a3108b41);
    start = now_ns();
    measure("bytecmp-65-xor-0", 128, start, byteorder(65, 0), 0x165bb5bedeeb6001);
    start = now_ns();
    measure("bytecmp-65-xor-1", 128, start, byteorder(65, 1), 0x7c5b590c0bfcf559);
    start = now_ns();
    measure("bytecmp-65-xor-128", 128, start, byteorder(65, 128), 0xbbc43cdd04e56053);
    start = now_ns();
    measure("bytecmp-65-xor-255", 128, start, byteorder(65, 255), 0x671a0b64a8e02d15);
    start = now_ns();
    measure("bytecmp-127-xor-0", 128, start, byteorder(127, 0), 0xeb10837a42000001);
    start = now_ns();
    measure("bytecmp-127-xor-1", 128, start, byteorder(127, 1), 0xd4ef33a172558d);
    start = now_ns();
    measure("bytecmp-127-xor-128", 128, start, byteorder(127, 128), 0xa6cd9b0f1951c6d3);
    start = now_ns();
    measure("bytecmp-127-xor-255", 128, start, byteorder(127, 255), 0x3e6a9e467c73a6cd);
}
