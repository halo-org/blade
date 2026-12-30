#define _POSIX_C_SOURCE 200809L
#include "pulsehalves.h"
#include "../timer.h"

static uint64_t pulsehalves(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsehalves_sample(h, i, n, level);
    return h;
}

void bench_pulsehalves(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsehalves-7-level-2", 64, start, pulsehalves(7, 2), 0x741a6b4a4301eff4);
    start = now_ns();
    measure("pulsehalves-7-level-5", 64, start, pulsehalves(7, 5), 0xfa6f0670a81b138d);
    start = now_ns();
    measure("pulsehalves-7-level-9", 64, start, pulsehalves(7, 9), 0x79481909be52ed66);
    start = now_ns();
    measure("pulsehalves-7-level-14", 64, start, pulsehalves(7, 14), 0x6e087269a0812e22);
    start = now_ns();
    measure("pulsehalves-13-level-2", 64, start, pulsehalves(13, 2), 0x8e3514c0b3541e50);
    start = now_ns();
    measure("pulsehalves-13-level-5", 64, start, pulsehalves(13, 5), 0xd0e36dfb69f0838d);
    start = now_ns();
    measure("pulsehalves-13-level-9", 64, start, pulsehalves(13, 9), 0xfeb169fb9b92c022);
    start = now_ns();
    measure("pulsehalves-13-level-14", 64, start, pulsehalves(13, 14), 0x892e086a3084b066);
    start = now_ns();
    measure("pulsehalves-20-level-2", 64, start, pulsehalves(20, 2), 0x8488cf627390ed06);
    start = now_ns();
    measure("pulsehalves-20-level-5", 64, start, pulsehalves(20, 5), 0xd3141e86d9470d49);
    start = now_ns();
    measure("pulsehalves-20-level-9", 64, start, pulsehalves(20, 9), 0xfc845ced9ede1e38);
    start = now_ns();
    measure("pulsehalves-20-level-14", 64, start, pulsehalves(20, 14), 0x96612e434f6ff635);
    start = now_ns();
    measure("pulsehalves-32-level-2", 64, start, pulsehalves(32, 2), 0xf0a08134155efdb9);
    start = now_ns();
    measure("pulsehalves-32-level-5", 64, start, pulsehalves(32, 5), 0x12d284275d9967db);
    start = now_ns();
    measure("pulsehalves-32-level-9", 64, start, pulsehalves(32, 9), 0x67c238a6482ff853);
    start = now_ns();
    measure("pulsehalves-32-level-14", 64, start, pulsehalves(32, 14), 0x0eb58002a19b4222);
}
