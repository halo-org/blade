#define _POSIX_C_SOURCE 200809L
#include "seamcost.h"
#include "../timer.h"

static uint64_t seamcost(unsigned n, unsigned levels) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = seamcost_sample(h, i, n, levels);
    return h;
}

void bench_seamcost(void) {
    uint64_t start;
    start = now_ns();
    measure("seamcost-3-levels-2", 64, start, seamcost(3, 2), 0x0bbfc062304232fc);
    start = now_ns();
    measure("seamcost-3-levels-5", 64, start, seamcost(3, 5), 0x893daa3d8dbe01b3);
    start = now_ns();
    measure("seamcost-3-levels-11", 64, start, seamcost(3, 11), 0x94e65390d9c9747f);
    start = now_ns();
    measure("seamcost-3-levels-29", 64, start, seamcost(3, 29), 0xc1ccf87abf822a7e);
    start = now_ns();
    measure("seamcost-4-levels-2", 64, start, seamcost(4, 2), 0x4746fbfa8e3fb26f);
    start = now_ns();
    measure("seamcost-4-levels-5", 64, start, seamcost(4, 5), 0x117acbf3687582e0);
    start = now_ns();
    measure("seamcost-4-levels-11", 64, start, seamcost(4, 11), 0xdd1ca53fcd15a114);
    start = now_ns();
    measure("seamcost-4-levels-29", 64, start, seamcost(4, 29), 0x1ac7463b71c136ba);
    start = now_ns();
    measure("seamcost-6-levels-2", 64, start, seamcost(6, 2), 0x5aa4536813e09835);
    start = now_ns();
    measure("seamcost-6-levels-5", 64, start, seamcost(6, 5), 0x72754372f6ff37ee);
    start = now_ns();
    measure("seamcost-6-levels-11", 64, start, seamcost(6, 11), 0x50f24d3fa28382ab);
    start = now_ns();
    measure("seamcost-6-levels-29", 64, start, seamcost(6, 29), 0xb3eb1c67de4b6490);
    start = now_ns();
    measure("seamcost-8-levels-2", 64, start, seamcost(8, 2), 0x8bc31eb91cfec9cc);
    start = now_ns();
    measure("seamcost-8-levels-5", 64, start, seamcost(8, 5), 0x66733961c627500f);
    start = now_ns();
    measure("seamcost-8-levels-11", 64, start, seamcost(8, 11), 0xce385f99732d185c);
    start = now_ns();
    measure("seamcost-8-levels-29", 64, start, seamcost(8, 29), 0x4442077e009645f9);
}
