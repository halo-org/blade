#define _POSIX_C_SOURCE 200809L
#include "keyblocks.h"
#include "../timer.h"

static uint64_t keyblocks(unsigned width, unsigned saltlen, unsigned size) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 32; ++i)
        h = keyblocks_sample(h, i, width, saltlen, size);
    return h;
}

void bench_keyblocks(void) {
    uint64_t start;
    start = now_ns();
    measure("pbkdf-1-0-31", 32, start, keyblocks(1, 0, 31), 0x7d3a5d041373d003);
    start = now_ns();
    measure("pbkdf-1-0-32", 32, start, keyblocks(1, 0, 32), 0x42cb21937d1a9281);
    start = now_ns();
    measure("pbkdf-1-0-33", 32, start, keyblocks(1, 0, 33), 0x11f880f748200813);
    start = now_ns();
    measure("pbkdf-1-0-97", 32, start, keyblocks(1, 0, 97), 0xa726ded4521ae443);
    start = now_ns();
    measure("pbkdf-64-51-31", 32, start, keyblocks(64, 51, 31), 0x1f7ee97057d07767);
    start = now_ns();
    measure("pbkdf-64-51-32", 32, start, keyblocks(64, 51, 32), 0x736af69fd2249363);
    start = now_ns();
    measure("pbkdf-64-51-33", 32, start, keyblocks(64, 51, 33), 0xe6fa0f3eb23fc962);
    start = now_ns();
    measure("pbkdf-64-51-97", 32, start, keyblocks(64, 51, 97), 0xed7d0c22b4e3235f);
    start = now_ns();
    measure("pbkdf-65-52-31", 32, start, keyblocks(65, 52, 31), 0x8e110865f977f697);
    start = now_ns();
    measure("pbkdf-65-52-32", 32, start, keyblocks(65, 52, 32), 0xd7eefe72ec7a8d63);
    start = now_ns();
    measure("pbkdf-65-52-33", 32, start, keyblocks(65, 52, 33), 0x1e12a7f3af178cf7);
    start = now_ns();
    measure("pbkdf-65-52-97", 32, start, keyblocks(65, 52, 97), 0xa57b7b619103081a);
    start = now_ns();
    measure("pbkdf-129-64-31", 32, start, keyblocks(129, 64, 31), 0xb4ee86d56af12888);
    start = now_ns();
    measure("pbkdf-129-64-32", 32, start, keyblocks(129, 64, 32), 0x7d55e21f3fb20214);
    start = now_ns();
    measure("pbkdf-129-64-33", 32, start, keyblocks(129, 64, 33), 0x4d4aae632bef0767);
    start = now_ns();
    measure("pbkdf-129-64-97", 32, start, keyblocks(129, 64, 97), 0x4d58e108b6f4f25b);
}
