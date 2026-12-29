#define _POSIX_C_SOURCE 200809L
#include "objectkeys.h"
#include "../timer.h"

static uint64_t objectkeys(unsigned n, unsigned escape) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = objectkeys_sample(h, i, n, escape);
    return h;
}

void bench_objectkeys(void) {
    uint64_t start;
    start = now_ns();
    measure("key-1-byte-0", 64, start, objectkeys(1, 0), 0xf2cb5d207d438941);
    start = now_ns();
    measure("key-1-byte-31", 64, start, objectkeys(1, 31), 0x6fd7e32e621128c1);
    start = now_ns();
    measure("key-1-byte-34", 64, start, objectkeys(1, 34), 0xf4060be3f0433641);
    start = now_ns();
    measure("key-1-byte-92", 64, start, objectkeys(1, 92), 0xab9586bfa10e4241);
    start = now_ns();
    measure("key-7-byte-0", 64, start, objectkeys(7, 0), 0x3b7a1df80f8e4aff);
    start = now_ns();
    measure("key-7-byte-31", 64, start, objectkeys(7, 31), 0x7c5044222726ee5b);
    start = now_ns();
    measure("key-7-byte-34", 64, start, objectkeys(7, 34), 0xbbfcf19bc3ca6c83);
    start = now_ns();
    measure("key-7-byte-92", 64, start, objectkeys(7, 92), 0x11b321d88b4fc0eb);
    start = now_ns();
    measure("key-16-byte-0", 64, start, objectkeys(16, 0), 0x5dc11ff15e34759);
    start = now_ns();
    measure("key-16-byte-31", 64, start, objectkeys(16, 31), 0xc7db75de59bdf07d);
    start = now_ns();
    measure("key-16-byte-34", 64, start, objectkeys(16, 34), 0x409acadc7842bbdd);
    start = now_ns();
    measure("key-16-byte-92", 64, start, objectkeys(16, 92), 0x81f759b6d5447735);
    start = now_ns();
    measure("key-31-byte-0", 64, start, objectkeys(31, 0), 0x2412eaa00284174b);
    start = now_ns();
    measure("key-31-byte-31", 64, start, objectkeys(31, 31), 0x5f431ff8261ce6a7);
    start = now_ns();
    measure("key-31-byte-34", 64, start, objectkeys(31, 34), 0x21f08f06e217ad53);
    start = now_ns();
    measure("key-31-byte-92", 64, start, objectkeys(31, 92), 0xc264aa55671dc373);
}
