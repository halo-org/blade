#define _POSIX_C_SOURCE 200809L
#include "pulsefill.h"
#include "../timer.h"

static uint64_t pulsefill(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsefill_sample(h, i, n, level);
    return h;
}

void bench_pulsefill(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsefill-7-level-2", 64, start, pulsefill(7, 2), 0x8107f721aab49f4d);
    start = now_ns();
    measure("pulsefill-7-level-5", 64, start, pulsefill(7, 5), 0x20485d1cddf1bf6e);
    start = now_ns();
    measure("pulsefill-7-level-9", 64, start, pulsefill(7, 9), 0x3861ab0e8ac196fc);
    start = now_ns();
    measure("pulsefill-7-level-14", 64, start, pulsefill(7, 14), 0x685eeb27b81175bd);
    start = now_ns();
    measure("pulsefill-13-level-2", 64, start, pulsefill(13, 2), 0xdff663009edfa8f3);
    start = now_ns();
    measure("pulsefill-13-level-5", 64, start, pulsefill(13, 5), 0x113a88e25136f11a);
    start = now_ns();
    measure("pulsefill-13-level-9", 64, start, pulsefill(13, 9), 0xfc9092f81e2854b5);
    start = now_ns();
    measure("pulsefill-13-level-14", 64, start, pulsefill(13, 14), 0x1fc84a3968f970c1);
    start = now_ns();
    measure("pulsefill-20-level-2", 64, start, pulsefill(20, 2), 0xd8b63290dd9b4ef6);
    start = now_ns();
    measure("pulsefill-20-level-5", 64, start, pulsefill(20, 5), 0x4320fa55ab826e12);
    start = now_ns();
    measure("pulsefill-20-level-9", 64, start, pulsefill(20, 9), 0x2eba95dd88c29a5f);
    start = now_ns();
    measure("pulsefill-20-level-14", 64, start, pulsefill(20, 14), 0x098c4d80075eb518);
    start = now_ns();
    measure("pulsefill-32-level-2", 64, start, pulsefill(32, 2), 0xf8b00f4c52ee7a20);
    start = now_ns();
    measure("pulsefill-32-level-5", 64, start, pulsefill(32, 5), 0xfea1406ca2f50305);
    start = now_ns();
    measure("pulsefill-32-level-9", 64, start, pulsefill(32, 9), 0xa04f4df4b92c0719);
    start = now_ns();
    measure("pulsefill-32-level-14", 64, start, pulsefill(32, 14), 0x8072578b29bbd40b);
}
