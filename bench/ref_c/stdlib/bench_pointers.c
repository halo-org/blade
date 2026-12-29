#define _POSIX_C_SOURCE 200809L
#include "pointers.h"
#include "../timer.h"

static uint64_t pointers(unsigned width, unsigned depth) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) h = pointers_sample(h, i, width, depth);
    return h;
}

void bench_pointers(void) {
    uint64_t start;
    start = now_ns();
    measure("dns-links-1-width-1", 128, start, pointers(1, 1), 0x7b8ff50510bdac31);
    start = now_ns();
    measure("dns-links-1-width-14", 128, start, pointers(14, 1), 0x18473d5f524ef745);
    start = now_ns();
    measure("dns-links-1-width-15", 128, start, pointers(15, 1), 0x6d6562c94c243145);
    start = now_ns();
    measure("dns-links-1-width-63", 128, start, pointers(63, 1), 0x3192f71c1a015bd9);
    start = now_ns();
    measure("dns-links-8-width-1", 128, start, pointers(1, 8), 0x3208d4ad6911f443);
    start = now_ns();
    measure("dns-links-8-width-14", 128, start, pointers(14, 8), 0xa085f9ba48e46e2b);
    start = now_ns();
    measure("dns-links-8-width-15", 128, start, pointers(15, 8), 0xb444008a9638ebdf);
    start = now_ns();
    measure("dns-links-8-width-63", 128, start, pointers(63, 8), 0xe0d7c7d8fdea5133);
    start = now_ns();
    measure("dns-links-16-width-1", 128, start, pointers(1, 16), 0xd294c7b790e6272b);
    start = now_ns();
    measure("dns-links-16-width-14", 128, start, pointers(14, 16), 0x929d2b2734d811a1);
    start = now_ns();
    measure("dns-links-16-width-15", 128, start, pointers(15, 16), 0x1b35cf4bff203c69);
    start = now_ns();
    measure("dns-links-16-width-63", 128, start, pointers(63, 16), 0xd4d64907717ff1b3);
    start = now_ns();
    measure("dns-links-17-width-1", 128, start, pointers(1, 17), 0xe58e4b86e0f9aeeb);
    start = now_ns();
    measure("dns-links-17-width-14", 128, start, pointers(14, 17), 0x8e30118f60bb7521);
    start = now_ns();
    measure("dns-links-17-width-15", 128, start, pointers(15, 17), 0x668029e91da46b91);
    start = now_ns();
    measure("dns-links-17-width-63", 128, start, pointers(63, 17), 0xb91066ee39389df3);
}
