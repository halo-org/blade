#define _POSIX_C_SOURCE 200809L
#include "lineitems.h"
#include "../timer.h"

static uint64_t lineitems(unsigned n, unsigned base) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = lineitems_sample(h, i, n, base);
    return h;
}

void bench_lineitems(void) {
    uint64_t start;
    start = now_ns();
    measure("bill-1-base-0", 64, start, lineitems(1, 0), 0x666fc3459269b7e8);
    start = now_ns();
    measure("bill-1-base-9", 64, start, lineitems(1, 9), 0xba0dd5468dd75655);
    start = now_ns();
    measure("bill-1-base-990", 64, start, lineitems(1, 990), 0x5bf70646e80fe7e6);
    start = now_ns();
    measure("bill-1-base-99999999", 64, start, lineitems(1, 99999999), 0x8a3b3c5f2f369068);
    start = now_ns();
    measure("bill-3-base-0", 64, start, lineitems(3, 0), 0x6ddcb477e72ad1fa);
    start = now_ns();
    measure("bill-3-base-9", 64, start, lineitems(3, 9), 0xb590a4eaa833013);
    start = now_ns();
    measure("bill-3-base-990", 64, start, lineitems(3, 990), 0xcce737c3f165f53a);
    start = now_ns();
    measure("bill-3-base-99999999", 64, start, lineitems(3, 99999999), 0x84612b733bd02b03);
    start = now_ns();
    measure("bill-15-base-0", 64, start, lineitems(15, 0), 0x7c2d24925dedae84);
    start = now_ns();
    measure("bill-15-base-9", 64, start, lineitems(15, 9), 0xe6a218e74acb3c37);
    start = now_ns();
    measure("bill-15-base-990", 64, start, lineitems(15, 990), 0x444669ac76583b42);
    start = now_ns();
    measure("bill-15-base-99999999", 64, start, lineitems(15, 99999999), 0x854ce2fb11ad419f);
    start = now_ns();
    measure("bill-32-base-0", 64, start, lineitems(32, 0), 0x3bfa9e28846aba6e);
    start = now_ns();
    measure("bill-32-base-9", 64, start, lineitems(32, 9), 0xc9ff3c886cfc00da);
    start = now_ns();
    measure("bill-32-base-990", 64, start, lineitems(32, 990), 0x1f15087f7c068490);
    start = now_ns();
    measure("bill-32-base-99999999", 64, start, lineitems(32, 99999999), 0xf846b864e26530fa);
}
