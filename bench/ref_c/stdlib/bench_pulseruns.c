#define _POSIX_C_SOURCE 200809L
#include "pulseruns.h"
#include "../timer.h"

static uint64_t pulseruns(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulseruns_sample(h, i, n, level);
    return h;
}

void bench_pulseruns(void) {
    uint64_t start;
    start = now_ns();
    measure("pulseruns-7-level-2", 64, start, pulseruns(7, 2), 0x55c4db6b6a1ad751);
    start = now_ns();
    measure("pulseruns-7-level-5", 64, start, pulseruns(7, 5), 0x94177c46d145eb4b);
    start = now_ns();
    measure("pulseruns-7-level-9", 64, start, pulseruns(7, 9), 0x4047734ea23af6a1);
    start = now_ns();
    measure("pulseruns-7-level-14", 64, start, pulseruns(7, 14), 0x423fabaa8c7d7312);
    start = now_ns();
    measure("pulseruns-13-level-2", 64, start, pulseruns(13, 2), 0x5bd4ce5a01936bee);
    start = now_ns();
    measure("pulseruns-13-level-5", 64, start, pulseruns(13, 5), 0x646a232d611b6113);
    start = now_ns();
    measure("pulseruns-13-level-9", 64, start, pulseruns(13, 9), 0x2ea7a9a2c8ea39cf);
    start = now_ns();
    measure("pulseruns-13-level-14", 64, start, pulseruns(13, 14), 0x0de55124bb0a9781);
    start = now_ns();
    measure("pulseruns-20-level-2", 64, start, pulseruns(20, 2), 0x72c83ff604c35606);
    start = now_ns();
    measure("pulseruns-20-level-5", 64, start, pulseruns(20, 5), 0x18f859086a8e3953);
    start = now_ns();
    measure("pulseruns-20-level-9", 64, start, pulseruns(20, 9), 0x1ceeb5df96434d8d);
    start = now_ns();
    measure("pulseruns-20-level-14", 64, start, pulseruns(20, 14), 0x04568edd0ae0b609);
    start = now_ns();
    measure("pulseruns-32-level-2", 64, start, pulseruns(32, 2), 0x44e01e4cc403b584);
    start = now_ns();
    measure("pulseruns-32-level-5", 64, start, pulseruns(32, 5), 0x2ee2c7b32868a809);
    start = now_ns();
    measure("pulseruns-32-level-9", 64, start, pulseruns(32, 9), 0x4957614199663627);
    start = now_ns();
    measure("pulseruns-32-level-14", 64, start, pulseruns(32, 14), 0x1e7336b14650c451);
}
