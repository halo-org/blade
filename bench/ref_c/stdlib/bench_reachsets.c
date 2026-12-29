#define _POSIX_C_SOURCE 200809L
#include "reachsets.h"
#include "../timer.h"

static uint64_t reachsets(unsigned n, unsigned fan) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = reachsets_sample(h, i, n, fan);
    return h;
}

void bench_reachsets(void) {
    uint64_t start;
    start = now_ns();
    measure("reach-7-fan-1", 64, start, reachsets(7, 1), 0xc50e077421ab6a5d);
    start = now_ns();
    measure("reach-7-fan-2", 64, start, reachsets(7, 2), 0xc6f9946c4fe49366);
    start = now_ns();
    measure("reach-7-fan-3", 64, start, reachsets(7, 3), 0xa1148a07ff56ec2);
    start = now_ns();
    measure("reach-7-fan-4", 64, start, reachsets(7, 4), 0x74a649c31e49f0da);
    start = now_ns();
    measure("reach-13-fan-1", 64, start, reachsets(13, 1), 0xd93d0c34207b8a07);
    start = now_ns();
    measure("reach-13-fan-2", 64, start, reachsets(13, 2), 0x9ede74a94d68598a);
    start = now_ns();
    measure("reach-13-fan-3", 64, start, reachsets(13, 3), 0x806336b40487f44e);
    start = now_ns();
    measure("reach-13-fan-4", 64, start, reachsets(13, 4), 0x9791931d11d9ee6e);
    start = now_ns();
    measure("reach-24-fan-1", 64, start, reachsets(24, 1), 0xe1c318d263bbbf0e);
    start = now_ns();
    measure("reach-24-fan-2", 64, start, reachsets(24, 2), 0x39c2afc7a4030284);
    start = now_ns();
    measure("reach-24-fan-3", 64, start, reachsets(24, 3), 0x759193d3b6ca7966);
    start = now_ns();
    measure("reach-24-fan-4", 64, start, reachsets(24, 4), 0xcc6d5d0b83d2a99c);
    start = now_ns();
    measure("reach-32-fan-1", 64, start, reachsets(32, 1), 0x42c686687a284540);
    start = now_ns();
    measure("reach-32-fan-2", 64, start, reachsets(32, 2), 0xc5267a301de2338f);
    start = now_ns();
    measure("reach-32-fan-3", 64, start, reachsets(32, 3), 0xa417fed783b58960);
    start = now_ns();
    measure("reach-32-fan-4", 64, start, reachsets(32, 4), 0x404a4ccba7b5cc68);
}
