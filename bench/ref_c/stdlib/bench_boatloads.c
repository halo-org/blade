#define _POSIX_C_SOURCE 200809L
#include "boatloads.h"
#include "../timer.h"

static uint64_t boatloads(unsigned n, unsigned limit) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = boatloads_sample(h, i, n, limit);
    return h;
}

void bench_boatloads(void) {
    uint64_t start;
    start = now_ns();
    measure("boatloads-7-limit-5", 64, start, boatloads(7, 5), 0x41c6d78a0c096930);
    start = now_ns();
    measure("boatloads-7-limit-11", 64, start, boatloads(7, 11), 0xa82d06670dcf8ca1);
    start = now_ns();
    measure("boatloads-7-limit-31", 64, start, boatloads(7, 31), 0x6c05ddc129e9402c);
    start = now_ns();
    measure("boatloads-7-limit-64", 64, start, boatloads(7, 64), 0x0011ba56687dc5a6);
    start = now_ns();
    measure("boatloads-16-limit-5", 64, start, boatloads(16, 5), 0x83591565a9f66bcd);
    start = now_ns();
    measure("boatloads-16-limit-11", 64, start, boatloads(16, 11), 0x1f5b069c4b775335);
    start = now_ns();
    measure("boatloads-16-limit-31", 64, start, boatloads(16, 31), 0x6d07a4e2b563d7d2);
    start = now_ns();
    measure("boatloads-16-limit-64", 64, start, boatloads(16, 64), 0xfaa9d5c28b755c40);
    start = now_ns();
    measure("boatloads-31-limit-5", 64, start, boatloads(31, 5), 0xce721e231dfe3405);
    start = now_ns();
    measure("boatloads-31-limit-11", 64, start, boatloads(31, 11), 0xc0a64fcaf3a2be87);
    start = now_ns();
    measure("boatloads-31-limit-31", 64, start, boatloads(31, 31), 0x9382060130fde0af);
    start = now_ns();
    measure("boatloads-31-limit-64", 64, start, boatloads(31, 64), 0x85caeb5f677fc7fa);
    start = now_ns();
    measure("boatloads-48-limit-5", 64, start, boatloads(48, 5), 0x7318dff56e246c16);
    start = now_ns();
    measure("boatloads-48-limit-11", 64, start, boatloads(48, 11), 0xf12c09945491ddfa);
    start = now_ns();
    measure("boatloads-48-limit-31", 64, start, boatloads(48, 31), 0x8e12cd15be733452);
    start = now_ns();
    measure("boatloads-48-limit-64", 64, start, boatloads(48, 64), 0xabd0d6c8d9e30238);
}
