#define _POSIX_C_SOURCE 200809L
#include "pulsebrackets.h"
#include "../timer.h"

static uint64_t pulsebrackets(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulsebrackets_sample(h, i, n, level);
    return h;
}

void bench_pulsebrackets(void) {
    uint64_t start;
    start = now_ns();
    measure("pulsebrackets-7-level-2", 64, start, pulsebrackets(7, 2), 0xcf438f39fa25705c);
    start = now_ns();
    measure("pulsebrackets-7-level-5", 64, start, pulsebrackets(7, 5), 0x02b18067f2fa36cf);
    start = now_ns();
    measure("pulsebrackets-7-level-9", 64, start, pulsebrackets(7, 9), 0xbe9d1ec434a53cc1);
    start = now_ns();
    measure("pulsebrackets-7-level-14", 64, start, pulsebrackets(7, 14), 0xa75dc30528fc2046);
    start = now_ns();
    measure("pulsebrackets-13-level-2", 64, start, pulsebrackets(13, 2), 0xeab0fbb308f57716);
    start = now_ns();
    measure("pulsebrackets-13-level-5", 64, start, pulsebrackets(13, 5), 0x1c9c70a523b7a980);
    start = now_ns();
    measure("pulsebrackets-13-level-9", 64, start, pulsebrackets(13, 9), 0x349a731148ae6291);
    start = now_ns();
    measure("pulsebrackets-13-level-14", 64, start, pulsebrackets(13, 14), 0xd7b720bc7af1e4e6);
    start = now_ns();
    measure("pulsebrackets-20-level-2", 64, start, pulsebrackets(20, 2), 0xd8ff9c6e4e5a578c);
    start = now_ns();
    measure("pulsebrackets-20-level-5", 64, start, pulsebrackets(20, 5), 0x8eb0793bc9b71c09);
    start = now_ns();
    measure("pulsebrackets-20-level-9", 64, start, pulsebrackets(20, 9), 0xe9d440c6e0aab84e);
    start = now_ns();
    measure("pulsebrackets-20-level-14", 64, start, pulsebrackets(20, 14), 0x670cb4c7f4e494b7);
    start = now_ns();
    measure("pulsebrackets-32-level-2", 64, start, pulsebrackets(32, 2), 0xff17f7eb2b7d738d);
    start = now_ns();
    measure("pulsebrackets-32-level-5", 64, start, pulsebrackets(32, 5), 0x32268fab5cfa9fe3);
    start = now_ns();
    measure("pulsebrackets-32-level-9", 64, start, pulsebrackets(32, 9), 0xbe32152ecc69d946);
    start = now_ns();
    measure("pulsebrackets-32-level-14", 64, start, pulsebrackets(32, 14), 0xa21ec7b4ed59b5a0);
}
