#define _POSIX_C_SOURCE 200809L
#include "deckalign.h"
#include "../timer.h"

static uint64_t deckalign(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = deckalign_sample(h, i, n, reach);
    return h;
}

void bench_deckalign(void) {
    uint64_t start;
    start = now_ns();
    measure("deckalign-8-reach-4", 64, start, deckalign(8, 4), 0xe24b49460b5b6d5b);
    start = now_ns();
    measure("deckalign-8-reach-5", 64, start, deckalign(8, 5), 0x895c46fde0cb61ce);
    start = now_ns();
    measure("deckalign-8-reach-6", 64, start, deckalign(8, 6), 0x6278ae70a5f646b1);
    start = now_ns();
    measure("deckalign-8-reach-8", 64, start, deckalign(8, 8), 0xe0d97a5baca3c063);
    start = now_ns();
    measure("deckalign-13-reach-4", 64, start, deckalign(13, 4), 0x883f104a98d69883);
    start = now_ns();
    measure("deckalign-13-reach-5", 64, start, deckalign(13, 5), 0xa5cbb4f52cd561db);
    start = now_ns();
    measure("deckalign-13-reach-6", 64, start, deckalign(13, 6), 0x62d918c8609629a6);
    start = now_ns();
    measure("deckalign-13-reach-8", 64, start, deckalign(13, 8), 0x35cf71ffe4d7a283);
    start = now_ns();
    measure("deckalign-21-reach-4", 64, start, deckalign(21, 4), 0x90aab98c4eb9e87b);
    start = now_ns();
    measure("deckalign-21-reach-5", 64, start, deckalign(21, 5), 0x1a45f2b7989d8f66);
    start = now_ns();
    measure("deckalign-21-reach-6", 64, start, deckalign(21, 6), 0x3f4df8d9d3bed9a0);
    start = now_ns();
    measure("deckalign-21-reach-8", 64, start, deckalign(21, 8), 0xe16e6e432353b2dd);
    start = now_ns();
    measure("deckalign-32-reach-4", 64, start, deckalign(32, 4), 0x7aef6bbac73fb0ac);
    start = now_ns();
    measure("deckalign-32-reach-5", 64, start, deckalign(32, 5), 0xc7772f3fb857838a);
    start = now_ns();
    measure("deckalign-32-reach-6", 64, start, deckalign(32, 6), 0xea666ee4fe6f42db);
    start = now_ns();
    measure("deckalign-32-reach-8", 64, start, deckalign(32, 8), 0xf0e17581e6b27fdb);
}
