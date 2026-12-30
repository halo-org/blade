#define _POSIX_C_SOURCE 200809L
#include "treedists.h"
#include "../timer.h"

static uint64_t treedists(unsigned n, unsigned span) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = treedists_sample(h, i, n, span);
    return h;
}

void bench_treedists(void) {
    uint64_t start;
    start = now_ns();
    measure("treedists-6-span-1", 64, start, treedists(6, 1), 0xa028d8fb980cd658);
    start = now_ns();
    measure("treedists-6-span-2", 64, start, treedists(6, 2), 0x6b7ba740cce5ed94);
    start = now_ns();
    measure("treedists-6-span-4", 64, start, treedists(6, 4), 0xe8be62131004c9d5);
    start = now_ns();
    measure("treedists-6-span-32", 64, start, treedists(6, 32), 0x57c3249659dca401);
    start = now_ns();
    measure("treedists-11-span-1", 64, start, treedists(11, 1), 0x8ed736eb4e0f9445);
    start = now_ns();
    measure("treedists-11-span-2", 64, start, treedists(11, 2), 0x103fd618b10abd35);
    start = now_ns();
    measure("treedists-11-span-4", 64, start, treedists(11, 4), 0x51aecabebdd97753);
    start = now_ns();
    measure("treedists-11-span-32", 64, start, treedists(11, 32), 0x68ef9e92bd61d446);
    start = now_ns();
    measure("treedists-19-span-1", 64, start, treedists(19, 1), 0xc89bb98723d757f9);
    start = now_ns();
    measure("treedists-19-span-2", 64, start, treedists(19, 2), 0x281af27a7e3cd5b8);
    start = now_ns();
    measure("treedists-19-span-4", 64, start, treedists(19, 4), 0x90e267c0fc568a50);
    start = now_ns();
    measure("treedists-19-span-32", 64, start, treedists(19, 32), 0xba0ef6db13544895);
    start = now_ns();
    measure("treedists-32-span-1", 64, start, treedists(32, 1), 0x7b9b5e37f3769469);
    start = now_ns();
    measure("treedists-32-span-2", 64, start, treedists(32, 2), 0x12cc3d34ab87ba55);
    start = now_ns();
    measure("treedists-32-span-4", 64, start, treedists(32, 4), 0xac7ada0246e7e373);
    start = now_ns();
    measure("treedists-32-span-32", 64, start, treedists(32, 32), 0x845fb31131acb4ad);
}
