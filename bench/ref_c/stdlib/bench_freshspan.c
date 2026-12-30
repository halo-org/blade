#define _POSIX_C_SOURCE 200809L
#include "freshspan.h"
#include "../timer.h"

static uint64_t freshspan(unsigned n, unsigned alphabet) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = freshspan_sample(h, i, n, alphabet);
    return h;
}

void bench_freshspan(void) {
    uint64_t start;
    start = now_ns();
    measure("freshspan-5-alphabet-2", 64, start, freshspan(5, 2), 0xde4fa1d26b641792);
    start = now_ns();
    measure("freshspan-5-alphabet-5", 64, start, freshspan(5, 5), 0x35edc1de7621ad78);
    start = now_ns();
    measure("freshspan-5-alphabet-11", 64, start, freshspan(5, 11), 0x8180d93f9a0c965c);
    start = now_ns();
    measure("freshspan-5-alphabet-26", 64, start, freshspan(5, 26), 0x7d36e6fb8eab6348);
    start = now_ns();
    measure("freshspan-13-alphabet-2", 64, start, freshspan(13, 2), 0xe5f05421522057f3);
    start = now_ns();
    measure("freshspan-13-alphabet-5", 64, start, freshspan(13, 5), 0x29672ad94777c027);
    start = now_ns();
    measure("freshspan-13-alphabet-11", 64, start, freshspan(13, 11), 0x7cbd1461d4ffe42a);
    start = now_ns();
    measure("freshspan-13-alphabet-26", 64, start, freshspan(13, 26), 0x6787439147c73d28);
    start = now_ns();
    measure("freshspan-33-alphabet-2", 64, start, freshspan(33, 2), 0x247fc4a5549106cb);
    start = now_ns();
    measure("freshspan-33-alphabet-5", 64, start, freshspan(33, 5), 0x1a5db93507bbde89);
    start = now_ns();
    measure("freshspan-33-alphabet-11", 64, start, freshspan(33, 11), 0x67623e95585417ea);
    start = now_ns();
    measure("freshspan-33-alphabet-26", 64, start, freshspan(33, 26), 0x560c0e6321d85bb8);
    start = now_ns();
    measure("freshspan-64-alphabet-2", 64, start, freshspan(64, 2), 0xf98ed6c5d9832cb6);
    start = now_ns();
    measure("freshspan-64-alphabet-5", 64, start, freshspan(64, 5), 0xadb47880955f1ecd);
    start = now_ns();
    measure("freshspan-64-alphabet-11", 64, start, freshspan(64, 11), 0x28547ff22256ebae);
    start = now_ns();
    measure("freshspan-64-alphabet-26", 64, start, freshspan(64, 26), 0xd8cec71ca3012fa4);
}
