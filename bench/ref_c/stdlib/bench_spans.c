#define _POSIX_C_SOURCE 200809L
#include "spans.h"
#include "../timer.h"

static uint64_t search(unsigned period, unsigned width, int mark) {
    uint8_t src[128], needle[64];
    for (unsigned j = 0; j < sizeof src; ++j) src[j] = j%period;
    for (unsigned j = 0; j < sizeof needle; ++j) needle[j] = j%period;
    if (mark) needle[width-1] = 255;
    uint64_t h = 1;
    for (unsigned i = 0; i < 2048; ++i) {
        size_t n = (i*41)%129, pivot = (i*7)%128;
        uint8_t saved = src[pivot];
        src[pivot] = 255;
        size_t pos = span_search(src, n, needle, width);
        h = fold(h, pos);
        if (pos < n) h = fold(h, src[pos]);
        src[pivot] = saved;
    }
    return h;
}

static uint64_t trim(unsigned left, unsigned right, unsigned fill) {
    uint64_t h = 1;
    uint8_t src[128];
    for (unsigned i = 0; i < 2048; ++i) {
        size_t a = (i*left)%64, b = (i*right)%64, offset;
        memset(src, fill, sizeof src);
        memset(src+a, i, sizeof src-a-b);
        size_t n = span_strip(src, sizeof src, &offset);
        h = fold(fold(h, offset), n);
        for (size_t j = 0; j < n; ++j) h = fold(h, src[offset+j]);
    }
    return h;
}

void bench_spans(void) {
    uint64_t start;
    start = now_ns();
    measure("span-empty", 2048, start, search(1, 0, 0), 0x1165a9b578a9b814);
    start = now_ns();
    measure("span-single", 2048, start, search(1, 1, 1), 0x2ec672508e56999c);
    start = now_ns();
    measure("span-adjacent", 2048, start, search(1, 2, 1), 0x8d6b404bef8f8d56);
    start = now_ns();
    measure("span-overlap", 2048, start, search(1, 31, 1), 0x41f7944eff146d07);
    start = now_ns();
    measure("span-half", 2048, start, search(1, 64, 1), 0x8c9551b5b77fee56);
    start = now_ns();
    measure("span-periodic", 2048, start, search(2, 11, 1), 0xaae75abe958484ce);
    start = now_ns();
    measure("span-stride", 2048, start, search(7, 8, 1), 0x1734d7ab3f7674d6);
    start = now_ns();
    measure("span-prefix", 2048, start, search(13, 63, 0), 0x9f6b0031f4b21c75);
    start = now_ns();
    measure("strip-leading", 2048, start, trim(5, 0, 9), 0xc473216714952239);
    start = now_ns();
    measure("strip-trailing", 2048, start, trim(0, 13, 10), 0x9b9418baaed50c41);
    start = now_ns();
    measure("strip-vertical", 2048, start, trim(1, 7, 11), 0x72c3bb0165a8a541);
    start = now_ns();
    measure("strip-form", 2048, start, trim(7, 3, 12), 0xe3e334c6018ee781);
    start = now_ns();
    measure("strip-return", 2048, start, trim(9, 9, 13), 0x2c16d78071ec3b51);
    start = now_ns();
    measure("strip-space", 2048, start, trim(3, 15, 32), 0x2aa0059d80cc4a81);
}
