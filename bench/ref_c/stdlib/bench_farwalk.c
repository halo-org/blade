#define _POSIX_C_SOURCE 200809L
#include "farwalk.h"
#include "../timer.h"

static uint64_t farwalk(unsigned n, unsigned side) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = farwalk_sample(h, i, n, side);
    return h;
}

void bench_farwalk(void) {
    uint64_t start;
    start = now_ns();
    measure("farwalk-6-side-2", 64, start, farwalk(6, 2), 0x3e6926e056532807);
    start = now_ns();
    measure("farwalk-6-side-3", 64, start, farwalk(6, 3), 0x812ebc7f755f7a8d);
    start = now_ns();
    measure("farwalk-6-side-5", 64, start, farwalk(6, 5), 0x19620a9c12fedeab);
    start = now_ns();
    measure("farwalk-6-side-11", 64, start, farwalk(6, 11), 0x7b30fcf851ad9565);
    start = now_ns();
    measure("farwalk-13-side-2", 64, start, farwalk(13, 2), 0xb92ff65385a0d615);
    start = now_ns();
    measure("farwalk-13-side-3", 64, start, farwalk(13, 3), 0x22eed57ddae5edab);
    start = now_ns();
    measure("farwalk-13-side-5", 64, start, farwalk(13, 5), 0x18978feb7960b456);
    start = now_ns();
    measure("farwalk-13-side-11", 64, start, farwalk(13, 11), 0x598e4666f402c9c1);
    start = now_ns();
    measure("farwalk-21-side-2", 64, start, farwalk(21, 2), 0x4ae342f189b17a39);
    start = now_ns();
    measure("farwalk-21-side-3", 64, start, farwalk(21, 3), 0x4c1bc102132ffd99);
    start = now_ns();
    measure("farwalk-21-side-5", 64, start, farwalk(21, 5), 0xc0353aad366e3f69);
    start = now_ns();
    measure("farwalk-21-side-11", 64, start, farwalk(21, 11), 0x9ab07d2eef09a27e);
    start = now_ns();
    measure("farwalk-32-side-2", 64, start, farwalk(32, 2), 0x74c048ff9ba65cec);
    start = now_ns();
    measure("farwalk-32-side-3", 64, start, farwalk(32, 3), 0x2827f771d59ae914);
    start = now_ns();
    measure("farwalk-32-side-5", 64, start, farwalk(32, 5), 0xb367fa4f682f58ef);
    start = now_ns();
    measure("farwalk-32-side-11", 64, start, farwalk(32, 11), 0x7da663a196734073);
}
