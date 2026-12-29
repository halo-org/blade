#define _POSIX_C_SOURCE 200809L
#include "bracketmap.h"
#include "../timer.h"

static uint64_t bracketmap(unsigned n, unsigned density) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = bracketmap_sample(h, i, n, density);
    return h;
}

void bench_bracketmap(void) {
    uint64_t start;
    start = now_ns();
    measure("bracketmap-11-density-3", 64, start, bracketmap(11, 3), 0x9606c6b67665c1b8);
    start = now_ns();
    measure("bracketmap-11-density-7", 64, start, bracketmap(11, 7), 0x6212c13f81d5aae7);
    start = now_ns();
    measure("bracketmap-11-density-9", 64, start, bracketmap(11, 9), 0x715e14e4f16446ec);
    start = now_ns();
    measure("bracketmap-11-density-13", 64, start, bracketmap(11, 13), 0x574839bd02256c86);
    start = now_ns();
    measure("bracketmap-24-density-3", 64, start, bracketmap(24, 3), 0x4a8db7e5e67e631e);
    start = now_ns();
    measure("bracketmap-24-density-7", 64, start, bracketmap(24, 7), 0x4ce93e817133db84);
    start = now_ns();
    measure("bracketmap-24-density-9", 64, start, bracketmap(24, 9), 0x444de688bb5d2c12);
    start = now_ns();
    measure("bracketmap-24-density-13", 64, start, bracketmap(24, 13), 0xa0d699d2bb0a4c82);
    start = now_ns();
    measure("bracketmap-41-density-3", 64, start, bracketmap(41, 3), 0xa6d58ec5fb82cffa);
    start = now_ns();
    measure("bracketmap-41-density-7", 64, start, bracketmap(41, 7), 0x4bc204595e3cf9e4);
    start = now_ns();
    measure("bracketmap-41-density-9", 64, start, bracketmap(41, 9), 0x5a6bf2f634330ce4);
    start = now_ns();
    measure("bracketmap-41-density-13", 64, start, bracketmap(41, 13), 0x9dfd83d9192378f1);
    start = now_ns();
    measure("bracketmap-64-density-3", 64, start, bracketmap(64, 3), 0xbf6bee27f8162fe9);
    start = now_ns();
    measure("bracketmap-64-density-7", 64, start, bracketmap(64, 7), 0xfab738a60a29c72e);
    start = now_ns();
    measure("bracketmap-64-density-9", 64, start, bracketmap(64, 9), 0xd720ec0bae7ec781);
    start = now_ns();
    measure("bracketmap-64-density-13", 64, start, bracketmap(64, 13), 0xabf3b18498891ffe);
}
