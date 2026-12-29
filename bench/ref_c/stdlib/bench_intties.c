#define _POSIX_C_SOURCE 200809L
#include "intties.h"
#include "../timer.h"

static uint64_t intties(unsigned n, unsigned classes) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 96; ++i)
        h = intties_sample(h, i, n, classes);
    return h;
}

void bench_intties(void) {
    uint64_t start;
    start = now_ns();
    measure("extrema-7-keys-1", 96, start, intties(7, 1), 0x428972cd171fc401);
    start = now_ns();
    measure("extrema-7-keys-2", 96, start, intties(7, 2), 0x9e02058eca1456a1);
    start = now_ns();
    measure("extrema-7-keys-7", 96, start, intties(7, 7), 0xfd1435934d7624df);
    start = now_ns();
    measure("extrema-7-keys-31", 96, start, intties(7, 31), 0xd57cb59c6a2d1c41);
    start = now_ns();
    measure("extrema-16-keys-1", 96, start, intties(16, 1), 0x873aac9553db5801);
    start = now_ns();
    measure("extrema-16-keys-2", 96, start, intties(16, 2), 0xc9b58fa482de2a1);
    start = now_ns();
    measure("extrema-16-keys-7", 96, start, intties(16, 7), 0xf53105749f2338bf);
    start = now_ns();
    measure("extrema-16-keys-31", 96, start, intties(16, 31), 0x96f3efbae916d881);
    start = now_ns();
    measure("extrema-33-keys-1", 96, start, intties(33, 1), 0xbf872df55c827c01);
    start = now_ns();
    measure("extrema-33-keys-2", 96, start, intties(33, 2), 0x3c9de75534f0ada1);
    start = now_ns();
    measure("extrema-33-keys-7", 96, start, intties(33, 7), 0x3eab69fcf31bcfdf);
    start = now_ns();
    measure("extrema-33-keys-31", 96, start, intties(33, 31), 0xc30299b36e5a4581);
    start = now_ns();
    measure("extrema-127-keys-1", 96, start, intties(127, 1), 0xaae24a3373504401);
    start = now_ns();
    measure("extrema-127-keys-2", 96, start, intties(127, 2), 0x7e71cd6d1e322421);
    start = now_ns();
    measure("extrema-127-keys-7", 96, start, intties(127, 7), 0xaff590637b51e09f);
    start = now_ns();
    measure("extrema-127-keys-31", 96, start, intties(127, 31), 0xccd56baf0553ee81);
}
