#define _POSIX_C_SOURCE 200809L
#include "rises.h"
#include "../timer.h"

static uint64_t rises(unsigned n, unsigned kinds) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = rises_sample(h, i, n, kinds);
    return h;
}

void bench_rises(void) {
    uint64_t start;
    start = now_ns();
    measure("rises-9-kinds-2", 64, start, rises(9, 2), 0xe418f40e42506110);
    start = now_ns();
    measure("rises-9-kinds-7", 64, start, rises(9, 7), 0x87c659d5f71550d1);
    start = now_ns();
    measure("rises-9-kinds-31", 64, start, rises(9, 31), 0x07a4ea1555cf8a0f);
    start = now_ns();
    measure("rises-9-kinds-257", 64, start, rises(9, 257), 0x15c21baf6b347bf3);
    start = now_ns();
    measure("rises-17-kinds-2", 64, start, rises(17, 2), 0x9508b7231b40f268);
    start = now_ns();
    measure("rises-17-kinds-7", 64, start, rises(17, 7), 0x09d1787f651d71dd);
    start = now_ns();
    measure("rises-17-kinds-31", 64, start, rises(17, 31), 0x8f67a998c3e68865);
    start = now_ns();
    measure("rises-17-kinds-257", 64, start, rises(17, 257), 0x22650c2d64b3bfe8);
    start = now_ns();
    measure("rises-33-kinds-2", 64, start, rises(33, 2), 0x6f4e26b1afcee814);
    start = now_ns();
    measure("rises-33-kinds-7", 64, start, rises(33, 7), 0x79de9f27854a6aaa);
    start = now_ns();
    measure("rises-33-kinds-31", 64, start, rises(33, 31), 0xb72973995083d039);
    start = now_ns();
    measure("rises-33-kinds-257", 64, start, rises(33, 257), 0xe5b418e1ad414292);
    start = now_ns();
    measure("rises-64-kinds-2", 64, start, rises(64, 2), 0x5f51228340228ad4);
    start = now_ns();
    measure("rises-64-kinds-7", 64, start, rises(64, 7), 0xfa07766e6f79c039);
    start = now_ns();
    measure("rises-64-kinds-31", 64, start, rises(64, 31), 0x98b08b14563d0558);
    start = now_ns();
    measure("rises-64-kinds-257", 64, start, rises(64, 257), 0x4e49cf3cd5fa1260);
}
