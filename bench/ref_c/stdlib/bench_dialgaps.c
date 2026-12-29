#define _POSIX_C_SOURCE 200809L
#include "dialgaps.h"
#include "../timer.h"

static uint64_t dialgaps(unsigned n, unsigned ticks) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = dialgaps_sample(h, i, n, ticks);
    return h;
}

void bench_dialgaps(void) {
    uint64_t start;
    start = now_ns();
    measure("dialgaps-4-ticks-7", 64, start, dialgaps(4, 7), 0xf48ee68c8860238c);
    start = now_ns();
    measure("dialgaps-4-ticks-16", 64, start, dialgaps(4, 16), 0xde40156b3350f508);
    start = now_ns();
    measure("dialgaps-4-ticks-61", 64, start, dialgaps(4, 61), 0xfd8c945fe2d2f5a0);
    start = now_ns();
    measure("dialgaps-4-ticks-128", 64, start, dialgaps(4, 128), 0x52f0e26bfe24a258);
    start = now_ns();
    measure("dialgaps-12-ticks-7", 64, start, dialgaps(12, 7), 0xb824ddbe0abd0c8);
    start = now_ns();
    measure("dialgaps-12-ticks-16", 64, start, dialgaps(12, 16), 0xed606f8fbd1c06fe);
    start = now_ns();
    measure("dialgaps-12-ticks-61", 64, start, dialgaps(12, 61), 0xbb3dbc9daa6d74a7);
    start = now_ns();
    measure("dialgaps-12-ticks-128", 64, start, dialgaps(12, 128), 0xa3e6296d4e785945);
    start = now_ns();
    measure("dialgaps-29-ticks-7", 64, start, dialgaps(29, 7), 0x7fefa24341e6620d);
    start = now_ns();
    measure("dialgaps-29-ticks-16", 64, start, dialgaps(29, 16), 0x649430cd5c0516c4);
    start = now_ns();
    measure("dialgaps-29-ticks-61", 64, start, dialgaps(29, 61), 0xdf432ca9cdfd2508);
    start = now_ns();
    measure("dialgaps-29-ticks-128", 64, start, dialgaps(29, 128), 0x7a9e2423035263ce);
    start = now_ns();
    measure("dialgaps-64-ticks-7", 64, start, dialgaps(64, 7), 0x9b74dfac480a05ad);
    start = now_ns();
    measure("dialgaps-64-ticks-16", 64, start, dialgaps(64, 16), 0xea198439fec68328);
    start = now_ns();
    measure("dialgaps-64-ticks-61", 64, start, dialgaps(64, 61), 0xb9d4b6483082c232);
    start = now_ns();
    measure("dialgaps-64-ticks-128", 64, start, dialgaps(64, 128), 0x44aef33191006384);
}
