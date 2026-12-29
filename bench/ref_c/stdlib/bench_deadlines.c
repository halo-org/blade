#define _POSIX_C_SOURCE 200809L
#include "deadlines.h"
#include "../timer.h"

static uint64_t deadlines(uint64_t x, uint64_t y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) h = deadlines_sample(h, i, x, y);
    return h;
}

void bench_deadlines(void) {
    uint64_t start;
    start = now_ns();
    measure("saturate-1-delay-3", 128, start, deadlines(1, 3), 0x2c1e4194a743ca4a);
    start = now_ns();
    measure("saturate-1-delay-11", 128, start, deadlines(1, 11), 0xf01e96cc08002c32);
    start = now_ns();
    measure("saturate-1-delay-29", 128, start, deadlines(1, 29), 0x7b43c48522d6e502);
    start = now_ns();
    measure("saturate-1-delay-67", 128, start, deadlines(1, 67), 0x0624bf0d77fd65b2);
    start = now_ns();
    measure("saturate-15-delay-3", 128, start, deadlines(15, 3), 0xe61e34577703d84a);
    start = now_ns();
    measure("saturate-15-delay-11", 128, start, deadlines(15, 11), 0x337a61e4b1fe888f);
    start = now_ns();
    measure("saturate-15-delay-29", 128, start, deadlines(15, 29), 0x8c11317ca31bdd22);
    start = now_ns();
    measure("saturate-15-delay-67", 128, start, deadlines(15, 67), 0x42fa1751719031ca);
    start = now_ns();
    measure("saturate-32-delay-3", 128, start, deadlines(32, 3), 0x1425e31bd1b07a08);
    start = now_ns();
    measure("saturate-32-delay-11", 128, start, deadlines(32, 11), 0xe873f0bd73bd4b62);
    start = now_ns();
    measure("saturate-32-delay-29", 128, start, deadlines(32, 29), 0x02fb09fb5ad8a8ad);
    start = now_ns();
    measure("saturate-32-delay-67", 128, start, deadlines(32, 67), 0xe767cf2ccbabe74e);
    start = now_ns();
    measure("saturate-63-delay-3", 128, start, deadlines(63, 3), 0x2c0e74c05cc9fbaa);
    start = now_ns();
    measure("saturate-63-delay-11", 128, start, deadlines(63, 11), 0x2fa40e710388f258);
    start = now_ns();
    measure("saturate-63-delay-29", 128, start, deadlines(63, 29), 0xb6658130f2bdcec2);
    start = now_ns();
    measure("saturate-63-delay-67", 128, start, deadlines(63, 67), 0x3aa80c10686835f0);
}
