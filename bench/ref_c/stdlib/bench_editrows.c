#define _POSIX_C_SOURCE 200809L
#include "editrows.h"
#include "../timer.h"

static uint64_t editrows(unsigned n, unsigned kinds) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = editrows_sample(h, i, n, kinds);
    return h;
}

void bench_editrows(void) {
    uint64_t start;
    start = now_ns();
    measure("editrows-5-kinds-2", 64, start, editrows(5, 2), 0x9156d8fe71d013c4);
    start = now_ns();
    measure("editrows-5-kinds-4", 64, start, editrows(5, 4), 0x8d7c543928d53382);
    start = now_ns();
    measure("editrows-5-kinds-13", 64, start, editrows(5, 13), 0x41bb1a34185ac9a6);
    start = now_ns();
    measure("editrows-5-kinds-256", 64, start, editrows(5, 256), 0xaf49af2198e29cea);
    start = now_ns();
    measure("editrows-12-kinds-2", 64, start, editrows(12, 2), 0x4bfd6534df89217a);
    start = now_ns();
    measure("editrows-12-kinds-4", 64, start, editrows(12, 4), 0x98b8d8f1252452ef);
    start = now_ns();
    measure("editrows-12-kinds-13", 64, start, editrows(12, 13), 0xe05b5c9ad0aeb71a);
    start = now_ns();
    measure("editrows-12-kinds-256", 64, start, editrows(12, 256), 0xb253f2f5c9874a5a);
    start = now_ns();
    measure("editrows-19-kinds-2", 64, start, editrows(19, 2), 0xe7cce3df0b4c40bb);
    start = now_ns();
    measure("editrows-19-kinds-4", 64, start, editrows(19, 4), 0x1e60a70ca44b39c7);
    start = now_ns();
    measure("editrows-19-kinds-13", 64, start, editrows(19, 13), 0xb4f6c1d39b69784e);
    start = now_ns();
    measure("editrows-19-kinds-256", 64, start, editrows(19, 256), 0xdad04ca9c1cab9e6);
    start = now_ns();
    measure("editrows-32-kinds-2", 64, start, editrows(32, 2), 0x92da93f586fd6ef1);
    start = now_ns();
    measure("editrows-32-kinds-4", 64, start, editrows(32, 4), 0x5a1a00da25085364);
    start = now_ns();
    measure("editrows-32-kinds-13", 64, start, editrows(32, 13), 0x5c469165b1da6be4);
    start = now_ns();
    measure("editrows-32-kinds-256", 64, start, editrows(32, 256), 0x79c3bc6c2b578661);
}
