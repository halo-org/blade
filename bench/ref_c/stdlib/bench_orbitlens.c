#define _POSIX_C_SOURCE 200809L
#include "orbitlens.h"
#include "../timer.h"

static uint64_t orbitlens(unsigned n, unsigned stride) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = orbitlens_sample(h, i, n, stride);
    return h;
}

void bench_orbitlens(void) {
    uint64_t start;
    start = now_ns();
    measure("orbitlens-4-stride-2", 64, start, orbitlens(4, 2), 0x499e3c9bcecf8cf1);
    start = now_ns();
    measure("orbitlens-4-stride-4", 64, start, orbitlens(4, 4), 0xe729b6daa0e657e9);
    start = now_ns();
    measure("orbitlens-4-stride-11", 64, start, orbitlens(4, 11), 0xdec2d3ac16ef6a6a);
    start = now_ns();
    measure("orbitlens-4-stride-31", 64, start, orbitlens(4, 31), 0x4ae9af71f93b422a);
    start = now_ns();
    measure("orbitlens-9-stride-2", 64, start, orbitlens(9, 2), 0x9dbbf8cda47ea825);
    start = now_ns();
    measure("orbitlens-9-stride-4", 64, start, orbitlens(9, 4), 0x27592ce676ea23f5);
    start = now_ns();
    measure("orbitlens-9-stride-11", 64, start, orbitlens(9, 11), 0xf2bba58420abd049);
    start = now_ns();
    measure("orbitlens-9-stride-31", 64, start, orbitlens(9, 31), 0x79ef34cb9659a131);
    start = now_ns();
    measure("orbitlens-17-stride-2", 64, start, orbitlens(17, 2), 0xbd1a31fffc43bbfd);
    start = now_ns();
    measure("orbitlens-17-stride-4", 64, start, orbitlens(17, 4), 0xac5936db4eb66798);
    start = now_ns();
    measure("orbitlens-17-stride-11", 64, start, orbitlens(17, 11), 0x2e0c4e4fe74a374d);
    start = now_ns();
    measure("orbitlens-17-stride-31", 64, start, orbitlens(17, 31), 0x8eb5f84daf2a1e16);
    start = now_ns();
    measure("orbitlens-32-stride-2", 64, start, orbitlens(32, 2), 0xbc2487bd28af809d);
    start = now_ns();
    measure("orbitlens-32-stride-4", 64, start, orbitlens(32, 4), 0x0c6fe8fd2689cfeb);
    start = now_ns();
    measure("orbitlens-32-stride-11", 64, start, orbitlens(32, 11), 0xb131981fc946fe15);
    start = now_ns();
    measure("orbitlens-32-stride-31", 64, start, orbitlens(32, 31), 0x61082823f1ff0d37);
}
