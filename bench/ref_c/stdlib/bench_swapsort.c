#define _POSIX_C_SOURCE 200809L
#include "swapsort.h"
#include "../timer.h"

static uint64_t swapsort(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = swapsort_sample(h, i, n, reach);
    return h;
}

void bench_swapsort(void) {
    uint64_t start;
    start = now_ns();
    measure("swapsort-8-reach-4", 64, start, swapsort(8, 4), 0xe7405ef6c4015d38);
    start = now_ns();
    measure("swapsort-8-reach-5", 64, start, swapsort(8, 5), 0x128fd7568a4982b3);
    start = now_ns();
    measure("swapsort-8-reach-6", 64, start, swapsort(8, 6), 0x76cf231073895e18);
    start = now_ns();
    measure("swapsort-8-reach-8", 64, start, swapsort(8, 8), 0xd5d42d97cc620c14);
    start = now_ns();
    measure("swapsort-13-reach-4", 64, start, swapsort(13, 4), 0x111f681132a65a75);
    start = now_ns();
    measure("swapsort-13-reach-5", 64, start, swapsort(13, 5), 0xcd7162a9dfbfaa27);
    start = now_ns();
    measure("swapsort-13-reach-6", 64, start, swapsort(13, 6), 0x02721c0870b8abcf);
    start = now_ns();
    measure("swapsort-13-reach-8", 64, start, swapsort(13, 8), 0xcc2fc9381ccc7b9b);
    start = now_ns();
    measure("swapsort-21-reach-4", 64, start, swapsort(21, 4), 0x3c7e2f52fb2c24bd);
    start = now_ns();
    measure("swapsort-21-reach-5", 64, start, swapsort(21, 5), 0x8b0e46df9973358f);
    start = now_ns();
    measure("swapsort-21-reach-6", 64, start, swapsort(21, 6), 0x378c2d97af72041b);
    start = now_ns();
    measure("swapsort-21-reach-8", 64, start, swapsort(21, 8), 0x821a5fd6120c9e83);
    start = now_ns();
    measure("swapsort-32-reach-4", 64, start, swapsort(32, 4), 0xc8ecafb2837f2d50);
    start = now_ns();
    measure("swapsort-32-reach-5", 64, start, swapsort(32, 5), 0xd3d33143c1a06a2a);
    start = now_ns();
    measure("swapsort-32-reach-6", 64, start, swapsort(32, 6), 0xe7ed44a483cce053);
    start = now_ns();
    measure("swapsort-32-reach-8", 64, start, swapsort(32, 8), 0x5a82694cb12af804);
}
