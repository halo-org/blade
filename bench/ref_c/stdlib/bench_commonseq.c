#define _POSIX_C_SOURCE 200809L
#include "commonseq.h"
#include "../timer.h"

static uint64_t commonseq(unsigned n, unsigned kinds) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = commonseq_sample(h, i, n, kinds);
    return h;
}

void bench_commonseq(void) {
    uint64_t start;
    start = now_ns();
    measure("commonseq-7-kinds-2", 64, start, commonseq(7, 2), 0x169e43c389382cdb);
    start = now_ns();
    measure("commonseq-7-kinds-4", 64, start, commonseq(7, 4), 0x479912f6ab2b870f);
    start = now_ns();
    measure("commonseq-7-kinds-11", 64, start, commonseq(7, 11), 0x87548d6d8d083135);
    start = now_ns();
    measure("commonseq-7-kinds-256", 64, start, commonseq(7, 256), 0xe00ccfc532d51061);
    start = now_ns();
    measure("commonseq-16-kinds-2", 64, start, commonseq(16, 2), 0xbfc8edae827bfeb0);
    start = now_ns();
    measure("commonseq-16-kinds-4", 64, start, commonseq(16, 4), 0xbbbd5f2f545c1d66);
    start = now_ns();
    measure("commonseq-16-kinds-11", 64, start, commonseq(16, 11), 0x453d8125f39f998a);
    start = now_ns();
    measure("commonseq-16-kinds-256", 64, start, commonseq(16, 256), 0x86e2d22fc8937fde);
    start = now_ns();
    measure("commonseq-29-kinds-2", 64, start, commonseq(29, 2), 0x3cf4c40ea60b797e);
    start = now_ns();
    measure("commonseq-29-kinds-4", 64, start, commonseq(29, 4), 0xfda8f6ce87549d93);
    start = now_ns();
    measure("commonseq-29-kinds-11", 64, start, commonseq(29, 11), 0x9839be26f6774f73);
    start = now_ns();
    measure("commonseq-29-kinds-256", 64, start, commonseq(29, 256), 0x06e7c1adeb756db6);
    start = now_ns();
    measure("commonseq-48-kinds-2", 64, start, commonseq(48, 2), 0xfa5b8e9a5dc1547c);
    start = now_ns();
    measure("commonseq-48-kinds-4", 64, start, commonseq(48, 4), 0x9513a6c65df23e63);
    start = now_ns();
    measure("commonseq-48-kinds-11", 64, start, commonseq(48, 11), 0x0618bce408c97d68);
    start = now_ns();
    measure("commonseq-48-kinds-256", 64, start, commonseq(48, 256), 0xc525d74ecc557d4d);
}
