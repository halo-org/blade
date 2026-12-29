#define _POSIX_C_SOURCE 200809L
#include "rimwalk.h"
#include "../timer.h"

static uint64_t rimwalk(unsigned n, unsigned stride) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = rimwalk_sample(h, i, n, stride);
    return h;
}

void bench_rimwalk(void) {
    uint64_t start;
    start = now_ns();
    measure("circle-7-step-1", 64, start, rimwalk(7, 1), 0x48cce14d70d3b3e1);
    start = now_ns();
    measure("circle-7-step-3", 64, start, rimwalk(7, 3), 0xd9bd52165ac583b9);
    start = now_ns();
    measure("circle-7-step-17", 64, start, rimwalk(7, 17), 0xbd4e0151552e0df5);
    start = now_ns();
    measure("circle-7-step-61", 64, start, rimwalk(7, 61), 0x0f1aa04714c5d885);
    start = now_ns();
    measure("circle-33-step-1", 64, start, rimwalk(33, 1), 0x2ee0a83ddbe6d445);
    start = now_ns();
    measure("circle-33-step-3", 64, start, rimwalk(33, 3), 0x5f0427da16d923e7);
    start = now_ns();
    measure("circle-33-step-17", 64, start, rimwalk(33, 17), 0x8d71139cb09f79c9);
    start = now_ns();
    measure("circle-33-step-61", 64, start, rimwalk(33, 61), 0xf382a30a442920e3);
    start = now_ns();
    measure("circle-65-step-1", 64, start, rimwalk(65, 1), 0x77d3ed9bd2d267c3);
    start = now_ns();
    measure("circle-65-step-3", 64, start, rimwalk(65, 3), 0xd50cdbc243d74135);
    start = now_ns();
    measure("circle-65-step-17", 64, start, rimwalk(65, 17), 0xc517c5c01f7e6c0d);
    start = now_ns();
    measure("circle-65-step-61", 64, start, rimwalk(65, 61), 0x4efb425a35b1eff5);
    start = now_ns();
    measure("circle-97-step-1", 64, start, rimwalk(97, 1), 0xefccbcc35ab13df7);
    start = now_ns();
    measure("circle-97-step-3", 64, start, rimwalk(97, 3), 0x59b5b716cd23e657);
    start = now_ns();
    measure("circle-97-step-17", 64, start, rimwalk(97, 17), 0x00940adf2636e187);
    start = now_ns();
    measure("circle-97-step-61", 64, start, rimwalk(97, 61), 0x96455e12fa3f15e5);
}
