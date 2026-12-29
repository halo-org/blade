#define _POSIX_C_SOURCE 200809L
#include "borders.h"
#include "../timer.h"

static uint64_t borders(unsigned n, unsigned period) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = borders_sample(h, i, n, period);
    return h;
}

void bench_borders(void) {
    uint64_t start;
    start = now_ns();
    measure("border-16-period-1", 64, start, borders(16, 1), 0x06bdd598a6437dd3);
    start = now_ns();
    measure("border-16-period-3", 64, start, borders(16, 3), 0xf4b252a49d40501a);
    start = now_ns();
    measure("border-16-period-7", 64, start, borders(16, 7), 0xb0d2f07272c3290b);
    start = now_ns();
    measure("border-16-period-13", 64, start, borders(16, 13), 0xf90f8dfe911e80df);
    start = now_ns();
    measure("border-33-period-1", 64, start, borders(33, 1), 0xdca5a1dd6b2b248c);
    start = now_ns();
    measure("border-33-period-3", 64, start, borders(33, 3), 0xce2cbf07b00d898d);
    start = now_ns();
    measure("border-33-period-7", 64, start, borders(33, 7), 0xad90350e06d1704a);
    start = now_ns();
    measure("border-33-period-13", 64, start, borders(33, 13), 0xce33a2751396b2e9);
    start = now_ns();
    measure("border-63-period-1", 64, start, borders(63, 1), 0x6cd8a67d2464ce43);
    start = now_ns();
    measure("border-63-period-3", 64, start, borders(63, 3), 0x0ceb331034885ddb);
    start = now_ns();
    measure("border-63-period-7", 64, start, borders(63, 7), 0x17a42b856371e607);
    start = now_ns();
    measure("border-63-period-13", 64, start, borders(63, 13), 0xa4d3b4cf3af5c21b);
    start = now_ns();
    measure("border-96-period-1", 64, start, borders(96, 1), 0x8376a6186b6fc1f8);
    start = now_ns();
    measure("border-96-period-3", 64, start, borders(96, 3), 0x1f90df158f642084);
    start = now_ns();
    measure("border-96-period-7", 64, start, borders(96, 7), 0x45518ab5b7acc6f5);
    start = now_ns();
    measure("border-96-period-13", 64, start, borders(96, 13), 0xc6677f22af061a8d);
}
