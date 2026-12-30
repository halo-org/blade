#define _POSIX_C_SOURCE 200809L
#include "rangetree.h"
#include "../timer.h"

static uint64_t rangetree(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = rangetree_sample(h, i, n, reach);
    return h;
}

void bench_rangetree(void) {
    uint64_t start;
    start = now_ns();
    measure("rangetree-8-reach-4", 64, start, rangetree(8, 4), 0x3b6002ca803576d9);
    start = now_ns();
    measure("rangetree-8-reach-5", 64, start, rangetree(8, 5), 0x6009608978c64d52);
    start = now_ns();
    measure("rangetree-8-reach-6", 64, start, rangetree(8, 6), 0x859d5c454d2d58b5);
    start = now_ns();
    measure("rangetree-8-reach-8", 64, start, rangetree(8, 8), 0x69197f615ea0ecd1);
    start = now_ns();
    measure("rangetree-13-reach-4", 64, start, rangetree(13, 4), 0x26dcd627c1b6781f);
    start = now_ns();
    measure("rangetree-13-reach-5", 64, start, rangetree(13, 5), 0xef020519e1685e81);
    start = now_ns();
    measure("rangetree-13-reach-6", 64, start, rangetree(13, 6), 0x6eb2c1f7b748753a);
    start = now_ns();
    measure("rangetree-13-reach-8", 64, start, rangetree(13, 8), 0xbb1744856665cda8);
    start = now_ns();
    measure("rangetree-21-reach-4", 64, start, rangetree(21, 4), 0x37e3dd037be43db5);
    start = now_ns();
    measure("rangetree-21-reach-5", 64, start, rangetree(21, 5), 0x10552cb44b54685e);
    start = now_ns();
    measure("rangetree-21-reach-6", 64, start, rangetree(21, 6), 0xe54ab18caff12f22);
    start = now_ns();
    measure("rangetree-21-reach-8", 64, start, rangetree(21, 8), 0x8d0f25a9cd0c0fc9);
    start = now_ns();
    measure("rangetree-32-reach-4", 64, start, rangetree(32, 4), 0xbbe15933e9ef67d4);
    start = now_ns();
    measure("rangetree-32-reach-5", 64, start, rangetree(32, 5), 0x1db69bb618100d99);
    start = now_ns();
    measure("rangetree-32-reach-6", 64, start, rangetree(32, 6), 0xcf8a89b790620c0e);
    start = now_ns();
    measure("rangetree-32-reach-8", 64, start, rangetree(32, 8), 0x12857d2b369b099a);
}
