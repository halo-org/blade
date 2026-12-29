#define _POSIX_C_SOURCE 200809L
#include "ranks.h"
#include "../timer.h"

static uint64_t ranks(unsigned n, unsigned groups) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) h = ranked_rows(h, i, n, groups);
    return h;
}

void bench_ranks(void) {
    uint64_t start;
    start = now_ns();
    measure("rank-15-keys-1", 128, start, ranks(15, 1), 0xfa8b898a5567406a);
    start = now_ns();
    measure("rank-15-keys-2", 128, start, ranks(15, 2), 0x57730257be83c001);
    start = now_ns();
    measure("rank-15-keys-13", 128, start, ranks(15, 13), 0xe98aa68e62c5fded);
    start = now_ns();
    measure("rank-15-keys-257", 128, start, ranks(15, 257), 0x8f5db377c63499fc);
    start = now_ns();
    measure("rank-16-keys-1", 128, start, ranks(16, 1), 0x5cbda7c7337ee1f1);
    start = now_ns();
    measure("rank-16-keys-2", 128, start, ranks(16, 2), 0xd0278238ca938001);
    start = now_ns();
    measure("rank-16-keys-13", 128, start, ranks(16, 13), 0x203c0e162bce8e55);
    start = now_ns();
    measure("rank-16-keys-257", 128, start, ranks(16, 257), 0xf9b4a216416026af);
    start = now_ns();
    measure("rank-17-keys-1", 128, start, ranks(17, 1), 0x6fad02167a53e94c);
    start = now_ns();
    measure("rank-17-keys-2", 128, start, ranks(17, 2), 0x8a27ac5e63190c01);
    start = now_ns();
    measure("rank-17-keys-13", 128, start, ranks(17, 13), 0xf56f9ee293fa3437);
    start = now_ns();
    measure("rank-17-keys-257", 128, start, ranks(17, 257), 0xf0e0c46ba1f8033a);
    start = now_ns();
    measure("rank-128-keys-1", 128, start, ranks(128, 1), 0xcb6ad72e7d735781);
    start = now_ns();
    measure("rank-128-keys-2", 128, start, ranks(128, 2), 0x52890de3a07c3001);
    start = now_ns();
    measure("rank-128-keys-13", 128, start, ranks(128, 13), 0xca365a428b4fc507);
    start = now_ns();
    measure("rank-128-keys-257", 128, start, ranks(128, 257), 0xe2c22fa57ccd5cee);
}
