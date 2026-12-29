#define _POSIX_C_SOURCE 200809L
#include "wraplines.h"
#include "../timer.h"

static uint64_t wraplines(unsigned n, unsigned columns) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = wraplines_sample(h, i, n, columns);
    return h;
}

void bench_wraplines(void) {
    uint64_t start;
    start = now_ns();
    measure("b64-14-wrap-4", 64, start, wraplines(14, 4), 0xf14f9dc4aa22f078);
    start = now_ns();
    measure("b64-14-wrap-8", 64, start, wraplines(14, 8), 0xf0f222a0777d5704);
    start = now_ns();
    measure("b64-14-wrap-16", 64, start, wraplines(14, 16), 0x813ff04e4827457c);
    start = now_ns();
    measure("b64-14-wrap-20", 64, start, wraplines(14, 20), 0x5722402247822e98);
    start = now_ns();
    measure("b64-57-wrap-4", 64, start, wraplines(57, 4), 0xb235478abae02691);
    start = now_ns();
    measure("b64-57-wrap-8", 64, start, wraplines(57, 8), 0x656c709212387f79);
    start = now_ns();
    measure("b64-57-wrap-16", 64, start, wraplines(57, 16), 0x954f0cb5789dc015);
    start = now_ns();
    measure("b64-57-wrap-20", 64, start, wraplines(57, 20), 0x7b82e208b242fea5);
    start = now_ns();
    measure("b64-115-wrap-4", 64, start, wraplines(115, 4), 0xdc1d6c21183fb472);
    start = now_ns();
    measure("b64-115-wrap-8", 64, start, wraplines(115, 8), 0xc357db29caa49d2e);
    start = now_ns();
    measure("b64-115-wrap-16", 64, start, wraplines(115, 16), 0xb60a1d28c66f295e);
    start = now_ns();
    measure("b64-115-wrap-20", 64, start, wraplines(115, 20), 0x223ef398399a8546);
    start = now_ns();
    measure("b64-191-wrap-4", 64, start, wraplines(191, 4), 0x4d3c117901bad6db);
    start = now_ns();
    measure("b64-191-wrap-8", 64, start, wraplines(191, 8), 0xe8ffa482d4345e1f);
    start = now_ns();
    measure("b64-191-wrap-16", 64, start, wraplines(191, 16), 0x626d30a23123e973);
    start = now_ns();
    measure("b64-191-wrap-20", 64, start, wraplines(191, 20), 0xfe79ba735d79addb);
}
