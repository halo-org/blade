#define _POSIX_C_SOURCE 200809L
#include "pulseunique.h"
#include "../timer.h"

static uint64_t pulseunique(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulseunique_sample(h, i, n, level);
    return h;
}

void bench_pulseunique(void) {
    uint64_t start;
    start = now_ns();
    measure("pulseunique-7-level-2", 64, start, pulseunique(7, 2), 0xc3756de35567b7b9);
    start = now_ns();
    measure("pulseunique-7-level-5", 64, start, pulseunique(7, 5), 0x09fbb0f6d8a454b7);
    start = now_ns();
    measure("pulseunique-7-level-9", 64, start, pulseunique(7, 9), 0xcc7fd26a789d4d36);
    start = now_ns();
    measure("pulseunique-7-level-14", 64, start, pulseunique(7, 14), 0x5a540130077ace29);
    start = now_ns();
    measure("pulseunique-13-level-2", 64, start, pulseunique(13, 2), 0x8fa2a429be87483f);
    start = now_ns();
    measure("pulseunique-13-level-5", 64, start, pulseunique(13, 5), 0x71a128c9a8f5be83);
    start = now_ns();
    measure("pulseunique-13-level-9", 64, start, pulseunique(13, 9), 0x8a0d3e1de1b8cfb0);
    start = now_ns();
    measure("pulseunique-13-level-14", 64, start, pulseunique(13, 14), 0xca98dca82e703a74);
    start = now_ns();
    measure("pulseunique-20-level-2", 64, start, pulseunique(20, 2), 0x7379ad726a10ad39);
    start = now_ns();
    measure("pulseunique-20-level-5", 64, start, pulseunique(20, 5), 0x07438a8cfed84977);
    start = now_ns();
    measure("pulseunique-20-level-9", 64, start, pulseunique(20, 9), 0xc1e3e91da14c3601);
    start = now_ns();
    measure("pulseunique-20-level-14", 64, start, pulseunique(20, 14), 0x5f393d603b792bae);
    start = now_ns();
    measure("pulseunique-32-level-2", 64, start, pulseunique(32, 2), 0xdbe0d8e15db0c6d7);
    start = now_ns();
    measure("pulseunique-32-level-5", 64, start, pulseunique(32, 5), 0xcd3c9803522a24c7);
    start = now_ns();
    measure("pulseunique-32-level-9", 64, start, pulseunique(32, 9), 0xc8dd51b4d221002e);
    start = now_ns();
    measure("pulseunique-32-level-14", 64, start, pulseunique(32, 14), 0x64cb669c3b237362);
}
