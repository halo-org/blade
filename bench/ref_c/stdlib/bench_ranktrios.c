#define _POSIX_C_SOURCE 200809L
#include "ranktrios.h"
#include "../timer.h"

static uint64_t ranktrios(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = ranktrios_sample(h, i, n, reach);
    return h;
}

void bench_ranktrios(void) {
    uint64_t start;
    start = now_ns();
    measure("ranktrios-8-reach-4", 64, start, ranktrios(8, 4), 0x0097def93427910d);
    start = now_ns();
    measure("ranktrios-8-reach-5", 64, start, ranktrios(8, 5), 0x76310953852ca641);
    start = now_ns();
    measure("ranktrios-8-reach-6", 64, start, ranktrios(8, 6), 0x529f31e61d2da7cf);
    start = now_ns();
    measure("ranktrios-8-reach-8", 64, start, ranktrios(8, 8), 0xda4aada189190fbb);
    start = now_ns();
    measure("ranktrios-13-reach-4", 64, start, ranktrios(13, 4), 0xb5d2cbeefbaacfeb);
    start = now_ns();
    measure("ranktrios-13-reach-5", 64, start, ranktrios(13, 5), 0x747bc6079f1abd0d);
    start = now_ns();
    measure("ranktrios-13-reach-6", 64, start, ranktrios(13, 6), 0x8a6cbd586d933d23);
    start = now_ns();
    measure("ranktrios-13-reach-8", 64, start, ranktrios(13, 8), 0x5f74ddfc67b4dd4b);
    start = now_ns();
    measure("ranktrios-21-reach-4", 64, start, ranktrios(21, 4), 0x74a49df16152924d);
    start = now_ns();
    measure("ranktrios-21-reach-5", 64, start, ranktrios(21, 5), 0xe398aaaf2356a67d);
    start = now_ns();
    measure("ranktrios-21-reach-6", 64, start, ranktrios(21, 6), 0xd15c3115302c5bcb);
    start = now_ns();
    measure("ranktrios-21-reach-8", 64, start, ranktrios(21, 8), 0x4b8d811acc4362bf);
    start = now_ns();
    measure("ranktrios-32-reach-4", 64, start, ranktrios(32, 4), 0x62f09371afd06393);
    start = now_ns();
    measure("ranktrios-32-reach-5", 64, start, ranktrios(32, 5), 0xb84025dc329519b9);
    start = now_ns();
    measure("ranktrios-32-reach-6", 64, start, ranktrios(32, 6), 0x23a9d6944526e453);
    start = now_ns();
    measure("ranktrios-32-reach-8", 64, start, ranktrios(32, 8), 0xf4be5eab73e7d5f1);
}
