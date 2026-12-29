#define _POSIX_C_SOURCE 200809L
#include "jsoncuts.h"
#include "../timer.h"

static uint64_t jsoncuts(uint64_t x, uint64_t y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 256; ++i) h = jsoncuts_sample(h, i, x, y);
    return h;
}

void bench_jsoncuts(void) {
    uint64_t start;
    start = now_ns();
    measure("jstr-0-escape", 256, start, jsoncuts(0, 0), 0xd757e0c4f4e54901);
    start = now_ns();
    measure("jstr-0-pair", 256, start, jsoncuts(0, 1), 0x3b1b3fda570423dd);
    start = now_ns();
    measure("jstr-0-low", 256, start, jsoncuts(0, 2), 0x24c9568a1abde501);
    start = now_ns();
    measure("jstr-0-digit", 256, start, jsoncuts(0, 3), 0x2008d98c2b0cccc1);
    start = now_ns();
    measure("jstr-1-escape", 256, start, jsoncuts(1, 0), 0xe8c04d279ed412d5);
    start = now_ns();
    measure("jstr-1-pair", 256, start, jsoncuts(1, 1), 0x5239bf08f8a7887e);
    start = now_ns();
    measure("jstr-1-low", 256, start, jsoncuts(1, 2), 0xb804831d76e70a99);
    start = now_ns();
    measure("jstr-1-digit", 256, start, jsoncuts(1, 3), 0x567bbbbfb613923d);
    start = now_ns();
    measure("jstr-7-escape", 256, start, jsoncuts(7, 0), 0x1a5ba81f36a79c22);
    start = now_ns();
    measure("jstr-7-pair", 256, start, jsoncuts(7, 1), 0xddcb0ac91046a01);
    start = now_ns();
    measure("jstr-7-low", 256, start, jsoncuts(7, 2), 0x8a91d8841324fc1d);
    start = now_ns();
    measure("jstr-7-digit", 256, start, jsoncuts(7, 3), 0xe0f0aeee6d39ebcd);
    start = now_ns();
    measure("jstr-31-escape", 256, start, jsoncuts(31, 0), 0xf9d1823f3ee0783c);
    start = now_ns();
    measure("jstr-31-pair", 256, start, jsoncuts(31, 1), 0xfb82cced8d5a9e1a);
    start = now_ns();
    measure("jstr-31-low", 256, start, jsoncuts(31, 2), 0x21efda510c98432c);
    start = now_ns();
    measure("jstr-31-digit", 256, start, jsoncuts(31, 3), 0x37ca14a043dfab2c);
}
