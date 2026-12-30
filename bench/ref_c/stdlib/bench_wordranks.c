#define _POSIX_C_SOURCE 200809L
#include "wordranks.h"
#include "../timer.h"

static uint64_t wordranks(unsigned n, unsigned kinds) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = wordranks_sample(h, i, n, kinds);
    return h;
}

void bench_wordranks(void) {
    uint64_t start;
    start = now_ns();
    measure("wordranks-4-kinds-1", 64, start, wordranks(4, 1), 0x04ef2efc131d5001);
    start = now_ns();
    measure("wordranks-4-kinds-2", 64, start, wordranks(4, 2), 0x2e3a8345d3272d24);
    start = now_ns();
    measure("wordranks-4-kinds-4", 64, start, wordranks(4, 4), 0xcdf8882a6839fb96);
    start = now_ns();
    measure("wordranks-4-kinds-11", 64, start, wordranks(4, 11), 0x055d2a89fdb369cd);
    start = now_ns();
    measure("wordranks-8-kinds-1", 64, start, wordranks(8, 1), 0x1b12196adcd26001);
    start = now_ns();
    measure("wordranks-8-kinds-2", 64, start, wordranks(8, 2), 0x73059e3c266a5525);
    start = now_ns();
    measure("wordranks-8-kinds-4", 64, start, wordranks(8, 4), 0x7c05f8f42f0b88ae);
    start = now_ns();
    measure("wordranks-8-kinds-11", 64, start, wordranks(8, 11), 0x7f10cae6a2548c43);
    start = now_ns();
    measure("wordranks-12-kinds-1", 64, start, wordranks(12, 1), 0x0bd95d98eaad3001);
    start = now_ns();
    measure("wordranks-12-kinds-2", 64, start, wordranks(12, 2), 0x46d7a9999d189e4a);
    start = now_ns();
    measure("wordranks-12-kinds-4", 64, start, wordranks(12, 4), 0xf81850be305c2b15);
    start = now_ns();
    measure("wordranks-12-kinds-11", 64, start, wordranks(12, 11), 0x8f7071db64406bd4);
    start = now_ns();
    measure("wordranks-18-kinds-1", 64, start, wordranks(18, 1), 0x73f2ca10c273d001);
    start = now_ns();
    measure("wordranks-18-kinds-2", 64, start, wordranks(18, 2), 0xfc9f8bb1a080b94a);
    start = now_ns();
    measure("wordranks-18-kinds-4", 64, start, wordranks(18, 4), 0xfb4a4f6618643550);
    start = now_ns();
    measure("wordranks-18-kinds-11", 64, start, wordranks(18, 11), 0x452b8ce2148a81c2);
}
