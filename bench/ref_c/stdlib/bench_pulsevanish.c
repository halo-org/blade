#define _POSIX_C_SOURCE 200809L
#include "pulsevanish.h"
#include "../timer.h"

static uint64_t pulsevanish(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsevanish_sample(h, i, n, level);
    return h;
}

void bench_pulsevanish(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsevanish-6-level-1", 64, start, pulsevanish(6, 1), 0xf121a5167a323a7e);
    start = now_ns();
    measure("pulsevanish-6-level-4", 64, start, pulsevanish(6, 4), 0x6aa85660f2175d2a);
    start = now_ns();
    measure("pulsevanish-6-level-10", 64, start, pulsevanish(6, 10), 0x123e01e73e1bdfd6);
    start = now_ns();
    measure("pulsevanish-6-level-15", 64, start, pulsevanish(6, 15), 0x1e654ab3f7e20753);
    start = now_ns();
    measure("pulsevanish-11-level-1", 64, start, pulsevanish(11, 1), 0xee2fbc48f6304e6c);
    start = now_ns();
    measure("pulsevanish-11-level-4", 64, start, pulsevanish(11, 4), 0x69c5ef2aa74c2c65);
    start = now_ns();
    measure("pulsevanish-11-level-10", 64, start, pulsevanish(11, 10), 0x7053244a7f716406);
    start = now_ns();
    measure("pulsevanish-11-level-15", 64, start, pulsevanish(11, 15), 0x0c0c3ad4f154ce8e);
    start = now_ns();
    measure("pulsevanish-19-level-1", 64, start, pulsevanish(19, 1), 0xf73fd117bcea3300);
    start = now_ns();
    measure("pulsevanish-19-level-4", 64, start, pulsevanish(19, 4), 0x17ef5318e11b82c9);
    start = now_ns();
    measure("pulsevanish-19-level-10", 64, start, pulsevanish(19, 10), 0x751ff075c0259830);
    start = now_ns();
    measure("pulsevanish-19-level-15", 64, start, pulsevanish(19, 15), 0x54a418fabee20e76);
    start = now_ns();
    measure("pulsevanish-32-level-1", 64, start, pulsevanish(32, 1), 0xa1ab0a2efedfa1ca);
    start = now_ns();
    measure("pulsevanish-32-level-4", 64, start, pulsevanish(32, 4), 0x23cb640b775872e3);
    start = now_ns();
    measure("pulsevanish-32-level-10", 64, start, pulsevanish(32, 10), 0xba520999ebb5ae12);
    start = now_ns();
    measure("pulsevanish-32-level-15", 64, start, pulsevanish(32, 15), 0xcfc160dadfd71751);
}
