#define _POSIX_C_SOURCE 200809L
#include "deltapack.h"
#include "../timer.h"

static uint64_t deltapack(unsigned n, unsigned span) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = deltapack_sample(h, i, n, span);
    return h;
}

void bench_deltapack(void) {
    uint64_t start;
    start = now_ns();
    measure("delta-3-span-1", 64, start, deltapack(3, 1), 0xa5383935a87dc7d2);
    start = now_ns();
    measure("delta-3-span-64", 64, start, deltapack(3, 64), 0x7487625bb8f8b4cd);
    start = now_ns();
    measure("delta-3-span-8192", 64, start, deltapack(3, 8192), 0x6fabee0d686a2722);
    start = now_ns();
    measure("delta-3-span-1048576", 64, start, deltapack(3, 1048576), 0xf2a40cef0815a5a7);
    start = now_ns();
    measure("delta-8-span-1", 64, start, deltapack(8, 1), 0xc5a609215342d9c9);
    start = now_ns();
    measure("delta-8-span-64", 64, start, deltapack(8, 64), 0x503fba18fdda0654);
    start = now_ns();
    measure("delta-8-span-8192", 64, start, deltapack(8, 8192), 0x33f8f7c7d1976f87);
    start = now_ns();
    measure("delta-8-span-1048576", 64, start, deltapack(8, 1048576), 0x494a4adbee86856a);
    start = now_ns();
    measure("delta-17-span-1", 64, start, deltapack(17, 1), 0x544b8386d19d4e4e);
    start = now_ns();
    measure("delta-17-span-64", 64, start, deltapack(17, 64), 0x1f1d1f7d1c1292e6);
    start = now_ns();
    measure("delta-17-span-8192", 64, start, deltapack(17, 8192), 0x2be9d1c09fd7401e);
    start = now_ns();
    measure("delta-17-span-1048576", 64, start, deltapack(17, 1048576), 0xe21c88a95978f992);
    start = now_ns();
    measure("delta-32-span-1", 64, start, deltapack(32, 1), 0x37676a9dfe1c291c);
    start = now_ns();
    measure("delta-32-span-64", 64, start, deltapack(32, 64), 0x25c4bf84be6968fe);
    start = now_ns();
    measure("delta-32-span-8192", 64, start, deltapack(32, 8192), 0x8b893b545a34c0f8);
    start = now_ns();
    measure("delta-32-span-1048576", 64, start, deltapack(32, 1048576), 0x9f3ec0b8cb687afe);
}
