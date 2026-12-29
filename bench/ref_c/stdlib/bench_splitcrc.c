#define _POSIX_C_SOURCE 200809L
#include "splitcrc.h"
#include "../timer.h"

static uint64_t splitcrc(unsigned x, unsigned y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 256; ++i) h = packet_crc(h, i, x, y);
    return h;
}

void bench_splitcrc(void) {
    uint64_t start;
    start = now_ns();
    measure("span-15-gap-0", 256, start, splitcrc(15, 0), 0x5e61f6256a41b51d);
    start = now_ns();
    measure("span-15-gap-1", 256, start, splitcrc(15, 1), 0x57a0c2cd7197dc3d);
    start = now_ns();
    measure("span-15-gap-7", 256, start, splitcrc(15, 7), 0xe2be28cc3d85d25d);
    start = now_ns();
    measure("span-15-gap-31", 256, start, splitcrc(15, 31), 0x274c007111bbf929);
    start = now_ns();
    measure("span-16-gap-0", 256, start, splitcrc(16, 0), 0xc584d1acb9abfd1d);
    start = now_ns();
    measure("span-16-gap-1", 256, start, splitcrc(16, 1), 0x47ea3178e7dc6487);
    start = now_ns();
    measure("span-16-gap-7", 256, start, splitcrc(16, 7), 0x6bf67e024b723271);
    start = now_ns();
    measure("span-16-gap-31", 256, start, splitcrc(16, 31), 0x3feac4893afc4847);
    start = now_ns();
    measure("span-63-gap-0", 256, start, splitcrc(63, 0), 0x70de7a1c37bcf741);
    start = now_ns();
    measure("span-63-gap-1", 256, start, splitcrc(63, 1), 0x5f55b632737e418d);
    start = now_ns();
    measure("span-63-gap-7", 256, start, splitcrc(63, 7), 0x223562d61df2ec39);
    start = now_ns();
    measure("span-63-gap-31", 256, start, splitcrc(63, 31), 0x9244839d7d7efbd1);
    start = now_ns();
    measure("span-128-gap-0", 256, start, splitcrc(128, 0), 0xb546c04e6b73e3a5);
    start = now_ns();
    measure("span-128-gap-1", 256, start, splitcrc(128, 1), 0x55ff3a3f369c1af0);
    start = now_ns();
    measure("span-128-gap-7", 256, start, splitcrc(128, 7), 0xed0c846759ed28ad);
    start = now_ns();
    measure("span-128-gap-31", 256, start, splitcrc(128, 31), 0xa75c994e47619178);
}
