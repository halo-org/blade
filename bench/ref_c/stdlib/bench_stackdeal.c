#define _POSIX_C_SOURCE 200809L
#include "stackdeal.h"
#include "../timer.h"

static uint64_t stackdeal(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = stackdeal_sample(h, i, n, reach);
    return h;
}

void bench_stackdeal(void) {
    uint64_t start;
    start = now_ns();
    measure("stackdeal-8-reach-4", 64, start, stackdeal(8, 4), 0x0e266ed799395f96);
    start = now_ns();
    measure("stackdeal-8-reach-5", 64, start, stackdeal(8, 5), 0x624a3f6e2c4f9381);
    start = now_ns();
    measure("stackdeal-8-reach-6", 64, start, stackdeal(8, 6), 0xc8a6837a6d15f185);
    start = now_ns();
    measure("stackdeal-8-reach-8", 64, start, stackdeal(8, 8), 0xd34c2bad7b4c458b);
    start = now_ns();
    measure("stackdeal-13-reach-4", 64, start, stackdeal(13, 4), 0x143a535432f5fddf);
    start = now_ns();
    measure("stackdeal-13-reach-5", 64, start, stackdeal(13, 5), 0x3c7fee63ad876af7);
    start = now_ns();
    measure("stackdeal-13-reach-6", 64, start, stackdeal(13, 6), 0xe9ae4b400f1b6311);
    start = now_ns();
    measure("stackdeal-13-reach-8", 64, start, stackdeal(13, 8), 0xfee8021c26b1aa88);
    start = now_ns();
    measure("stackdeal-21-reach-4", 64, start, stackdeal(21, 4), 0xea29202fe23adf30);
    start = now_ns();
    measure("stackdeal-21-reach-5", 64, start, stackdeal(21, 5), 0xff94f09a3958c1f6);
    start = now_ns();
    measure("stackdeal-21-reach-6", 64, start, stackdeal(21, 6), 0x95bb0498e0e665df);
    start = now_ns();
    measure("stackdeal-21-reach-8", 64, start, stackdeal(21, 8), 0x289237a6e5af6555);
    start = now_ns();
    measure("stackdeal-32-reach-4", 64, start, stackdeal(32, 4), 0xc9b9e39adfae171d);
    start = now_ns();
    measure("stackdeal-32-reach-5", 64, start, stackdeal(32, 5), 0x534ed3609e5a44f9);
    start = now_ns();
    measure("stackdeal-32-reach-6", 64, start, stackdeal(32, 6), 0x6da6d53eda327acf);
    start = now_ns();
    measure("stackdeal-32-reach-8", 64, start, stackdeal(32, 8), 0x742b7f264f683654);
}
