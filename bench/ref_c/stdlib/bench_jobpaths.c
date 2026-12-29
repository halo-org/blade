#define _POSIX_C_SOURCE 200809L
#include "jobpaths.h"
#include "../timer.h"

static uint64_t jobpaths(unsigned n, unsigned span) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = jobpaths_sample(h, i, n, span);
    return h;
}

void bench_jobpaths(void) {
    uint64_t start;
    start = now_ns();
    measure("jobs-4-span-1", 64, start, jobpaths(4, 1), 0xd59f3b10a5ccaac1);
    start = now_ns();
    measure("jobs-4-span-3", 64, start, jobpaths(4, 3), 0x6ca2396e270d49be);
    start = now_ns();
    measure("jobs-4-span-8", 64, start, jobpaths(4, 8), 0xa8a5eca0521de24a);
    start = now_ns();
    measure("jobs-4-span-21", 64, start, jobpaths(4, 21), 0xe70688173a7aaad);
    start = now_ns();
    measure("jobs-9-span-1", 64, start, jobpaths(9, 1), 0x54d927438f54c983);
    start = now_ns();
    measure("jobs-9-span-3", 64, start, jobpaths(9, 3), 0xddf0dfbddc662023);
    start = now_ns();
    measure("jobs-9-span-8", 64, start, jobpaths(9, 8), 0xbbb7cb8c048a53e3);
    start = now_ns();
    measure("jobs-9-span-21", 64, start, jobpaths(9, 21), 0xd9c43bd2951b5a9b);
    start = now_ns();
    measure("jobs-17-span-1", 64, start, jobpaths(17, 1), 0x9f95b9e1bd7a863a);
    start = now_ns();
    measure("jobs-17-span-3", 64, start, jobpaths(17, 3), 0x560816420804926c);
    start = now_ns();
    measure("jobs-17-span-8", 64, start, jobpaths(17, 8), 0x9bb960a2bc33723f);
    start = now_ns();
    measure("jobs-17-span-21", 64, start, jobpaths(17, 21), 0xc2908dc5571f78b7);
    start = now_ns();
    measure("jobs-32-span-1", 64, start, jobpaths(32, 1), 0xd5e65dc4a443f92);
    start = now_ns();
    measure("jobs-32-span-3", 64, start, jobpaths(32, 3), 0x6bb3f69e212a653f);
    start = now_ns();
    measure("jobs-32-span-8", 64, start, jobpaths(32, 8), 0x9f7f75d8f561e8e0);
    start = now_ns();
    measure("jobs-32-span-21", 64, start, jobpaths(32, 21), 0x4fd1ff230aec7f21);
}
