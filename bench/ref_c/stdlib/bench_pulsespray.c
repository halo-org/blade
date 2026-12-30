#define _POSIX_C_SOURCE 200809L
#include "pulsespray.h"
#include "../timer.h"

static uint64_t pulsespray(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsespray_sample(h, i, n, level);
    return h;
}

void bench_pulsespray(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsespray-6-level-1", 64, start, pulsespray(6, 1), 0xdd293924623ca264);
    start = now_ns();
    measure("pulsespray-6-level-4", 64, start, pulsespray(6, 4), 0xc1be67e6de31bc3b);
    start = now_ns();
    measure("pulsespray-6-level-10", 64, start, pulsespray(6, 10), 0xc349cd687c5a42df);
    start = now_ns();
    measure("pulsespray-6-level-15", 64, start, pulsespray(6, 15), 0x5a3896c5be3689d1);
    start = now_ns();
    measure("pulsespray-11-level-1", 64, start, pulsespray(11, 1), 0xffae0f607a38c9e1);
    start = now_ns();
    measure("pulsespray-11-level-4", 64, start, pulsespray(11, 4), 0x3f27edbe99b4fb0f);
    start = now_ns();
    measure("pulsespray-11-level-10", 64, start, pulsespray(11, 10), 0xeb09ead0008c8434);
    start = now_ns();
    measure("pulsespray-11-level-15", 64, start, pulsespray(11, 15), 0x177896149e21888e);
    start = now_ns();
    measure("pulsespray-19-level-1", 64, start, pulsespray(19, 1), 0x7a1a6958a447bc9b);
    start = now_ns();
    measure("pulsespray-19-level-4", 64, start, pulsespray(19, 4), 0x3c7136e2b5aa2c16);
    start = now_ns();
    measure("pulsespray-19-level-10", 64, start, pulsespray(19, 10), 0xbb9c1c5fd0c21068);
    start = now_ns();
    measure("pulsespray-19-level-15", 64, start, pulsespray(19, 15), 0xe607beb27fcb2052);
    start = now_ns();
    measure("pulsespray-32-level-1", 64, start, pulsespray(32, 1), 0x914032308513a410);
    start = now_ns();
    measure("pulsespray-32-level-4", 64, start, pulsespray(32, 4), 0x6cb257d9074e476d);
    start = now_ns();
    measure("pulsespray-32-level-10", 64, start, pulsespray(32, 10), 0x2b944a2700e5b546);
    start = now_ns();
    measure("pulsespray-32-level-15", 64, start, pulsespray(32, 15), 0x57a3cf796f1f7305);
}
