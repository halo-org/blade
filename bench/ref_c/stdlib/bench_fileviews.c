#define _POSIX_C_SOURCE 200809L
#include "fileviews.h"
#include "../timer.h"

static uint64_t fileviews(unsigned n, unsigned room) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 32; ++i)
        h = fileviews_sample(h, i, n, room);
    return h;
}

void bench_fileviews(void) {
    uint64_t start;
    start = now_ns();
    measure("file-2-room-0", 32, start, fileviews(2, 0), 0xd64716b71161b8e1);
    start = now_ns();
    measure("file-2-room-1", 32, start, fileviews(2, 1), 0x899199a5ec808261);
    start = now_ns();
    measure("file-2-room-31", 32, start, fileviews(2, 31), 0xfda9fa2d70c996a1);
    start = now_ns();
    measure("file-2-room-65", 32, start, fileviews(2, 65), 0xf05a58dca1069ce1);
    start = now_ns();
    measure("file-63-room-0", 32, start, fileviews(63, 0), 0x8d168b73d591c569);
    start = now_ns();
    measure("file-63-room-1", 32, start, fileviews(63, 1), 0xa53dde691ad7b6d9);
    start = now_ns();
    measure("file-63-room-31", 32, start, fileviews(63, 31), 0x28afdc328040a0e9);
    start = now_ns();
    measure("file-63-room-65", 32, start, fileviews(63, 65), 0xf19b86ef1d7861e9);
    start = now_ns();
    measure("file-4095-room-0", 32, start, fileviews(4095, 0), 0xf82cb9f2c701b527);
    start = now_ns();
    measure("file-4095-room-1", 32, start, fileviews(4095, 1), 0x268f96fe9f31b1e7);
    start = now_ns();
    measure("file-4095-room-31", 32, start, fileviews(4095, 31), 0x30b8840584a08ec7);
    start = now_ns();
    measure("file-4095-room-65", 32, start, fileviews(4095, 65), 0xf72e1a076cd47de7);
    start = now_ns();
    measure("file-4096-room-0", 32, start, fileviews(4096, 0), 0xb1546db2cfc52f55);
    start = now_ns();
    measure("file-4096-room-1", 32, start, fileviews(4096, 1), 0x8dc482ede3c873c1);
    start = now_ns();
    measure("file-4096-room-31", 32, start, fileviews(4096, 31), 0x656c8d66d20f1449);
    start = now_ns();
    measure("file-4096-room-65", 32, start, fileviews(4096, 65), 0x29caa5c7d9f0f595);
}
