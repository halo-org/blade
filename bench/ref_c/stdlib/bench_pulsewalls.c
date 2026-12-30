#define _POSIX_C_SOURCE 200809L
#include "pulsewalls.h"
#include "../timer.h"

static uint64_t pulsewalls(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsewalls_sample(h, i, n, level);
    return h;
}

void bench_pulsewalls(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsewalls-7-level-2", 64, start, pulsewalls(7, 2), 0x9b7cb42d4c9b1855);
    start = now_ns();
    measure("pulsewalls-7-level-5", 64, start, pulsewalls(7, 5), 0x279ac6b6802a226a);
    start = now_ns();
    measure("pulsewalls-7-level-9", 64, start, pulsewalls(7, 9), 0xe1856decc126e74f);
    start = now_ns();
    measure("pulsewalls-7-level-14", 64, start, pulsewalls(7, 14), 0xcb8906341e10c75c);
    start = now_ns();
    measure("pulsewalls-13-level-2", 64, start, pulsewalls(13, 2), 0x9f74df2c9b294556);
    start = now_ns();
    measure("pulsewalls-13-level-5", 64, start, pulsewalls(13, 5), 0x831228c3f21404db);
    start = now_ns();
    measure("pulsewalls-13-level-9", 64, start, pulsewalls(13, 9), 0xaf4173f5185a2328);
    start = now_ns();
    measure("pulsewalls-13-level-14", 64, start, pulsewalls(13, 14), 0x8fd7d8fc8600ca27);
    start = now_ns();
    measure("pulsewalls-20-level-2", 64, start, pulsewalls(20, 2), 0x7c3381c3bfd56c4f);
    start = now_ns();
    measure("pulsewalls-20-level-5", 64, start, pulsewalls(20, 5), 0x4b6d06b0a9ab8c6f);
    start = now_ns();
    measure("pulsewalls-20-level-9", 64, start, pulsewalls(20, 9), 0x4dba5ead77f0165c);
    start = now_ns();
    measure("pulsewalls-20-level-14", 64, start, pulsewalls(20, 14), 0x58d3dc77ef3191ff);
    start = now_ns();
    measure("pulsewalls-32-level-2", 64, start, pulsewalls(32, 2), 0xc1ffd75c8cf16fcd);
    start = now_ns();
    measure("pulsewalls-32-level-5", 64, start, pulsewalls(32, 5), 0xbf78bf2ccca47299);
    start = now_ns();
    measure("pulsewalls-32-level-9", 64, start, pulsewalls(32, 9), 0xe84da28ae4589222);
    start = now_ns();
    measure("pulsewalls-32-level-14", 64, start, pulsewalls(32, 14), 0xe5e640e9530a3e23);
}
