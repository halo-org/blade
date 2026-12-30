#define _POSIX_C_SOURCE 200809L
#include "gatewalk.h"
#include "../timer.h"

static uint64_t gatewalk(unsigned n, unsigned trips) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = gatewalk_sample(h, i, n, trips);
    return h;
}

void bench_gatewalk(void) {
    uint64_t start;
    start = now_ns();
    measure("gatewalk-4-trips-1", 64, start, gatewalk(4, 1), 0x1e2501ce09e162bd);
    start = now_ns();
    measure("gatewalk-4-trips-4", 64, start, gatewalk(4, 4), 0xa094ed54b4b5d6f0);
    start = now_ns();
    measure("gatewalk-4-trips-11", 64, start, gatewalk(4, 11), 0x5b59706ef12347ec);
    start = now_ns();
    measure("gatewalk-4-trips-32", 64, start, gatewalk(4, 32), 0x323c8953ea2e0ff3);
    start = now_ns();
    measure("gatewalk-9-trips-1", 64, start, gatewalk(9, 1), 0x42710ea09472b7f2);
    start = now_ns();
    measure("gatewalk-9-trips-4", 64, start, gatewalk(9, 4), 0x963a59435421a199);
    start = now_ns();
    measure("gatewalk-9-trips-11", 64, start, gatewalk(9, 11), 0x69a3b00a92e6e744);
    start = now_ns();
    measure("gatewalk-9-trips-32", 64, start, gatewalk(9, 32), 0x0fd22f2cc92552da);
    start = now_ns();
    measure("gatewalk-21-trips-1", 64, start, gatewalk(21, 1), 0xb034d0b207e645c8);
    start = now_ns();
    measure("gatewalk-21-trips-4", 64, start, gatewalk(21, 4), 0xb954bf2d6c2e0baa);
    start = now_ns();
    measure("gatewalk-21-trips-11", 64, start, gatewalk(21, 11), 0x6b1d6119b9e87fc4);
    start = now_ns();
    measure("gatewalk-21-trips-32", 64, start, gatewalk(21, 32), 0x576d53d0543d0c76);
    start = now_ns();
    measure("gatewalk-32-trips-1", 64, start, gatewalk(32, 1), 0x4602d39a6f7528fc);
    start = now_ns();
    measure("gatewalk-32-trips-4", 64, start, gatewalk(32, 4), 0x24a2f61988f46dd3);
    start = now_ns();
    measure("gatewalk-32-trips-11", 64, start, gatewalk(32, 11), 0x511d7c0cc33aba42);
    start = now_ns();
    measure("gatewalk-32-trips-32", 64, start, gatewalk(32, 32), 0x68220ba8e6ca6fd1);
}
