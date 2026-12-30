#define _POSIX_C_SOURCE 200809L
#include "boxloads.h"
#include "../timer.h"

static uint64_t boxloads(unsigned n, unsigned trucks) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = boxloads_sample(h, i, n, trucks);
    return h;
}

void bench_boxloads(void) {
    uint64_t start;
    start = now_ns();
    measure("boxloads-6-trucks-1", 64, start, boxloads(6, 1), 0xb4f2b42b1fd42a52);
    start = now_ns();
    measure("boxloads-6-trucks-2", 64, start, boxloads(6, 2), 0x9dc2546b0ef814e3);
    start = now_ns();
    measure("boxloads-6-trucks-4", 64, start, boxloads(6, 4), 0x576170fdca5149ce);
    start = now_ns();
    measure("boxloads-6-trucks-6", 64, start, boxloads(6, 6), 0x64bd06c7120b4954);
    start = now_ns();
    measure("boxloads-11-trucks-1", 64, start, boxloads(11, 1), 0x0a87d1ebcccee73b);
    start = now_ns();
    measure("boxloads-11-trucks-2", 64, start, boxloads(11, 2), 0x6f8151bf3b25b376);
    start = now_ns();
    measure("boxloads-11-trucks-4", 64, start, boxloads(11, 4), 0xfa6400cf4fc30ad3);
    start = now_ns();
    measure("boxloads-11-trucks-6", 64, start, boxloads(11, 6), 0x5fe89d2a3915fa9a);
    start = now_ns();
    measure("boxloads-18-trucks-1", 64, start, boxloads(18, 1), 0x2aa8a37a46457c4b);
    start = now_ns();
    measure("boxloads-18-trucks-2", 64, start, boxloads(18, 2), 0xb931378e32f79171);
    start = now_ns();
    measure("boxloads-18-trucks-4", 64, start, boxloads(18, 4), 0xb8d5d92ad8752e29);
    start = now_ns();
    measure("boxloads-18-trucks-6", 64, start, boxloads(18, 6), 0x4dfecad316bf9828);
    start = now_ns();
    measure("boxloads-27-trucks-1", 64, start, boxloads(27, 1), 0x465cca0728c6fd59);
    start = now_ns();
    measure("boxloads-27-trucks-2", 64, start, boxloads(27, 2), 0x0206944c1996c6b4);
    start = now_ns();
    measure("boxloads-27-trucks-4", 64, start, boxloads(27, 4), 0x986bb6ecc5f40e9c);
    start = now_ns();
    measure("boxloads-27-trucks-6", 64, start, boxloads(27, 6), 0x8e22994fd05b7998);
}
