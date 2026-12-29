#define _POSIX_C_SOURCE 200809L
#include "utfstrides.h"
#include "../timer.h"

static uint64_t utfstrides(unsigned n, unsigned width) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 48; ++i)
        h = utfstrides_sample(h, i, n, width);
    return h;
}

void bench_utfstrides(void) {
    uint64_t start;
    start = now_ns();
    measure("utfstride-7-width-1", 48, start, utfstrides(7, 1), 0xefa748aab2dbb87);
    start = now_ns();
    measure("utfstride-7-width-2", 48, start, utfstrides(7, 2), 0x206e22d9d2b48383);
    start = now_ns();
    measure("utfstride-7-width-3", 48, start, utfstrides(7, 3), 0x16fa3454062bce13);
    start = now_ns();
    measure("utfstride-7-width-4", 48, start, utfstrides(7, 4), 0xc0635012155cddd7);
    start = now_ns();
    measure("utfstride-8-width-1", 48, start, utfstrides(8, 1), 0x25165b04de59a731);
    start = now_ns();
    measure("utfstride-8-width-2", 48, start, utfstrides(8, 2), 0xec6995eafda416a9);
    start = now_ns();
    measure("utfstride-8-width-3", 48, start, utfstrides(8, 3), 0xb6c83a5994a841d9);
    start = now_ns();
    measure("utfstride-8-width-4", 48, start, utfstrides(8, 4), 0x5cad390f240f4a79);
    start = now_ns();
    measure("utfstride-9-width-1", 48, start, utfstrides(9, 1), 0x14299bce77224f87);
    start = now_ns();
    measure("utfstride-9-width-2", 48, start, utfstrides(9, 2), 0x86a708318b4c3857);
    start = now_ns();
    measure("utfstride-9-width-3", 48, start, utfstrides(9, 3), 0x7342682b3a2e3e57);
    start = now_ns();
    measure("utfstride-9-width-4", 48, start, utfstrides(9, 4), 0x36dd05c844d11c47);
    start = now_ns();
    measure("utfstride-31-width-1", 48, start, utfstrides(31, 1), 0xbb01ea53aef22d65);
    start = now_ns();
    measure("utfstride-31-width-2", 48, start, utfstrides(31, 2), 0x5be0fe8615e7f105);
    start = now_ns();
    measure("utfstride-31-width-3", 48, start, utfstrides(31, 3), 0xc7213f6c4a4ff651);
    start = now_ns();
    measure("utfstride-31-width-4", 48, start, utfstrides(31, 4), 0x2cf66f8539a25db9);
}
