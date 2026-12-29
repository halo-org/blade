#define _POSIX_C_SOURCE 200809L
#include "backrefs.h"
#include "../timer.h"

static uint64_t backrefs(unsigned gap, unsigned width) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 512; ++i) h = backrefs_sample(h, i, gap, width);
    return h;
}

void bench_backrefs(void) {
    uint64_t start;
    start = now_ns();
    measure("lz-pair-1-run-4", 512, start, backrefs(1, 4), 0xc59db703ded82401);
    start = now_ns();
    measure("lz-pair-1-run-31", 512, start, backrefs(1, 31), 0x7d6320be5e9bf001);
    start = now_ns();
    measure("lz-pair-1-run-127", 512, start, backrefs(1, 127), 0xa42a94025087cc01);
    start = now_ns();
    measure("lz-pair-1-run-131", 512, start, backrefs(1, 131), 0xee760c0d2833c401);
    start = now_ns();
    measure("lz-pair-3-run-4", 512, start, backrefs(3, 4), 0xd698857278fd25ba);
    start = now_ns();
    measure("lz-pair-3-run-31", 512, start, backrefs(3, 31), 0x23746253877bf91e);
    start = now_ns();
    measure("lz-pair-3-run-127", 512, start, backrefs(3, 127), 0xef20d6c9efce6a75);
    start = now_ns();
    measure("lz-pair-3-run-131", 512, start, backrefs(3, 131), 0x2075cc1953714c91);
    start = now_ns();
    measure("lz-pair-64-run-4", 512, start, backrefs(64, 4), 0xe0a86c3c2dec2141);
    start = now_ns();
    measure("lz-pair-64-run-31", 512, start, backrefs(64, 31), 0x1e4b114a871e6ddf);
    start = now_ns();
    measure("lz-pair-64-run-127", 512, start, backrefs(64, 127), 0xab2173b1df5ccd8e);
    start = now_ns();
    measure("lz-pair-64-run-131", 512, start, backrefs(64, 131), 0xfcd15abf36fcee26);
    start = now_ns();
    measure("lz-pair-128-run-4", 512, start, backrefs(128, 4), 0xa6bbe52b43ade281);
    start = now_ns();
    measure("lz-pair-128-run-31", 512, start, backrefs(128, 31), 0x5199929d47cd4dbd);
    start = now_ns();
    measure("lz-pair-128-run-127", 512, start, backrefs(128, 127), 0x9c23d8af5887a9bb);
    start = now_ns();
    measure("lz-pair-128-run-131", 512, start, backrefs(128, 131), 0xa08b0f8950691167);
}
