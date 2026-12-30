#define _POSIX_C_SOURCE 200809L
#include "gramcost.h"
#include "../timer.h"

static uint64_t gramcost(unsigned n, unsigned width) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = gramcost_sample(h, i, n, width);
    return h;
}

void bench_gramcost(void) {
    uint64_t start;
    start = now_ns();
    measure("gramcost-12-width-1", 64, start, gramcost(12, 1), 0x40ece65d1fe14462);
    start = now_ns();
    measure("gramcost-12-width-4", 64, start, gramcost(12, 4), 0x10edd17692935411);
    start = now_ns();
    measure("gramcost-12-width-8", 64, start, gramcost(12, 8), 0xdb840dfd7a93a3e8);
    start = now_ns();
    measure("gramcost-12-width-12", 64, start, gramcost(12, 12), 0x136a866d126f0f93);
    start = now_ns();
    measure("gramcost-20-width-1", 64, start, gramcost(20, 1), 0x1a80a9221d2b3754);
    start = now_ns();
    measure("gramcost-20-width-4", 64, start, gramcost(20, 4), 0x34325e3c8e5a4919);
    start = now_ns();
    measure("gramcost-20-width-8", 64, start, gramcost(20, 8), 0x5c4f0cafda697737);
    start = now_ns();
    measure("gramcost-20-width-12", 64, start, gramcost(20, 12), 0xfc01934c02a48596);
    start = now_ns();
    measure("gramcost-33-width-1", 64, start, gramcost(33, 1), 0xb0432190199903bb);
    start = now_ns();
    measure("gramcost-33-width-4", 64, start, gramcost(33, 4), 0x18ab453728ef5715);
    start = now_ns();
    measure("gramcost-33-width-8", 64, start, gramcost(33, 8), 0x592329e2c96720fb);
    start = now_ns();
    measure("gramcost-33-width-12", 64, start, gramcost(33, 12), 0xa4119f65d5829bc6);
    start = now_ns();
    measure("gramcost-48-width-1", 64, start, gramcost(48, 1), 0x55afd6e429e87d75);
    start = now_ns();
    measure("gramcost-48-width-4", 64, start, gramcost(48, 4), 0xbacaa046f50e78d4);
    start = now_ns();
    measure("gramcost-48-width-8", 64, start, gramcost(48, 8), 0x332d119d4e99388a);
    start = now_ns();
    measure("gramcost-48-width-12", 64, start, gramcost(48, 12), 0x2d2c9ad2138fb407);
}
