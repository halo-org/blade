#define _POSIX_C_SOURCE 200809L
#include "recode.h"
#include "../timer.h"

static uint64_t recode(size_t len, unsigned bits) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 1024; ++i)
        h = recode_block(h, len, bits, i);
    return h;
}

void bench_recode(void) {
    uint64_t start;
    start = now_ns();
    measure("recode-hex-1", 1024, start, recode(1, 4), 0xd534978410e14431);
    start = now_ns();
    measure("recode-hex-2", 1024, start, recode(2, 4), 0xdd1a6d7bd1159f51);
    start = now_ns();
    measure("recode-hex-3", 1024, start, recode(3, 4), 0xe28d27fc5c5bc06d);
    start = now_ns();
    measure("recode-hex-16", 1024, start, recode(16, 4), 0x370eec1dbd258891);
    start = now_ns();
    measure("recode-hex-31", 1024, start, recode(31, 4), 0x7726b2e809a8ec95);
    start = now_ns();
    measure("recode-hex-32", 1024, start, recode(32, 4), 0xab73b35bb68ec0f1);
    start = now_ns();
    measure("recode-hex-63", 1024, start, recode(63, 4), 0x1118aa7b3dac95c9);
    start = now_ns();
    measure("recode-hex-64", 1024, start, recode(64, 4), 0xcc368e3e5470cbc1);
    start = now_ns();
    measure("recode-b64-1", 1024, start, recode(1, 6), 0x75af0a3fce3463d1);
    start = now_ns();
    measure("recode-b64-2", 1024, start, recode(2, 6), 0x890f35eaeafc56b1);
    start = now_ns();
    measure("recode-b64-3", 1024, start, recode(3, 6), 0xf3221243fe333971);
    start = now_ns();
    measure("recode-b64-16", 1024, start, recode(16, 6), 0x4462b0a14b45de09);
    start = now_ns();
    measure("recode-b64-31", 1024, start, recode(31, 6), 0xc420e269c26b78b8);
    start = now_ns();
    measure("recode-b64-32", 1024, start, recode(32, 6), 0x3e94d5f59ca59f46);
    start = now_ns();
    measure("recode-b64-63", 1024, start, recode(63, 6), 0xf228625f85937427);
    start = now_ns();
    measure("recode-b64-64", 1024, start, recode(64, 6), 0xb538a1060de0ff7e);
}
