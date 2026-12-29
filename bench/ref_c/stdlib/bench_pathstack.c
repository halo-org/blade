#define _POSIX_C_SOURCE 200809L
#include "pathstack.h"
#include "../timer.h"

static uint64_t pathstack(unsigned n, unsigned stride) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pathstack_sample(h, i, n, stride);
    return h;
}

void bench_pathstack(void) {
    uint64_t start;
    start = now_ns();
    measure("parents-3-step-1", 64, start, pathstack(3, 1), 0xb8fc1fb30ee039fd);
    start = now_ns();
    measure("parents-3-step-2", 64, start, pathstack(3, 2), 0xc786cdf2420c65cf);
    start = now_ns();
    measure("parents-3-step-5", 64, start, pathstack(3, 5), 0x92441dd5c2c29e8);
    start = now_ns();
    measure("parents-3-step-11", 64, start, pathstack(3, 11), 0x6003434e77758990);
    start = now_ns();
    measure("parents-7-step-1", 64, start, pathstack(7, 1), 0x8f66113499c120fb);
    start = now_ns();
    measure("parents-7-step-2", 64, start, pathstack(7, 2), 0xa4fbbd469fed4179);
    start = now_ns();
    measure("parents-7-step-5", 64, start, pathstack(7, 5), 0x355edd84159db6d2);
    start = now_ns();
    measure("parents-7-step-11", 64, start, pathstack(7, 11), 0xd02792e61eff25ca);
    start = now_ns();
    measure("parents-16-step-1", 64, start, pathstack(16, 1), 0xb56dad5a275ec09d);
    start = now_ns();
    measure("parents-16-step-2", 64, start, pathstack(16, 2), 0xe4abd08c3cca49af);
    start = now_ns();
    measure("parents-16-step-5", 64, start, pathstack(16, 5), 0x3c8598cc70566fcc);
    start = now_ns();
    measure("parents-16-step-11", 64, start, pathstack(16, 11), 0xda99526caec8248d);
    start = now_ns();
    measure("parents-29-step-1", 64, start, pathstack(29, 1), 0x8a32b71049dbfa9d);
    start = now_ns();
    measure("parents-29-step-2", 64, start, pathstack(29, 2), 0xd2b3bbb09f3c9c0b);
    start = now_ns();
    measure("parents-29-step-5", 64, start, pathstack(29, 5), 0x42315efe8fd633aa);
    start = now_ns();
    measure("parents-29-step-11", 64, start, pathstack(29, 11), 0x5aad5420d722e318);
}
