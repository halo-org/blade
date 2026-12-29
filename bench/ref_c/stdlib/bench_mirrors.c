#define _POSIX_C_SOURCE 200809L
#include "mirrors.h"
#include "../timer.h"

static uint64_t mirrors(unsigned n, unsigned kinds) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = mirrors_sample(h, i, n, kinds);
    return h;
}

void bench_mirrors(void) {
    uint64_t start;
    start = now_ns();
    measure("mirrors-7-kinds-2", 64, start, mirrors(7, 2), 0x1c1c332cddb6d79e);
    start = now_ns();
    measure("mirrors-7-kinds-4", 64, start, mirrors(7, 4), 0x0155f0e0e87865e2);
    start = now_ns();
    measure("mirrors-7-kinds-13", 64, start, mirrors(7, 13), 0x12ad49d1fa04eb1e);
    start = now_ns();
    measure("mirrors-7-kinds-256", 64, start, mirrors(7, 256), 0x5749cc901fb2b394);
    start = now_ns();
    measure("mirrors-16-kinds-2", 64, start, mirrors(16, 2), 0x1a9fc5742c785efe);
    start = now_ns();
    measure("mirrors-16-kinds-4", 64, start, mirrors(16, 4), 0x2c110e5745b916a1);
    start = now_ns();
    measure("mirrors-16-kinds-13", 64, start, mirrors(16, 13), 0xd3a16b683919b8bc);
    start = now_ns();
    measure("mirrors-16-kinds-256", 64, start, mirrors(16, 256), 0x4ad0fc469297efd2);
    start = now_ns();
    measure("mirrors-29-kinds-2", 64, start, mirrors(29, 2), 0x0453b57e43504188);
    start = now_ns();
    measure("mirrors-29-kinds-4", 64, start, mirrors(29, 4), 0x3c19092c99780e8c);
    start = now_ns();
    measure("mirrors-29-kinds-13", 64, start, mirrors(29, 13), 0xfc717680f6e849cf);
    start = now_ns();
    measure("mirrors-29-kinds-256", 64, start, mirrors(29, 256), 0x3658972c1a03cb01);
    start = now_ns();
    measure("mirrors-48-kinds-2", 64, start, mirrors(48, 2), 0x6dfcffa011a76897);
    start = now_ns();
    measure("mirrors-48-kinds-4", 64, start, mirrors(48, 4), 0x4abb4da06fad0572);
    start = now_ns();
    measure("mirrors-48-kinds-13", 64, start, mirrors(48, 13), 0xe431d455457761f9);
    start = now_ns();
    measure("mirrors-48-kinds-256", 64, start, mirrors(48, 256), 0xcaced4e0aeaeeb98);
}
