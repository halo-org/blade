#define _POSIX_C_SOURCE 200809L
#include "halftri.h"
#include "../timer.h"

static uint64_t halftri(unsigned n, unsigned side) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = halftri_sample(h, i, n, side);
    return h;
}

void bench_halftri(void) {
    uint64_t start;
    start = now_ns();
    measure("halftri-5-side-2", 64, start, halftri(5, 2), 0x2ea083c605ae3065);
    start = now_ns();
    measure("halftri-5-side-3", 64, start, halftri(5, 3), 0x9b5ecb76f8c81b43);
    start = now_ns();
    measure("halftri-5-side-5", 64, start, halftri(5, 5), 0x8788db530676f390);
    start = now_ns();
    measure("halftri-5-side-11", 64, start, halftri(5, 11), 0xcd494a34f07b73dd);
    start = now_ns();
    measure("halftri-9-side-2", 64, start, halftri(9, 2), 0x5d04e7301ade3897);
    start = now_ns();
    measure("halftri-9-side-3", 64, start, halftri(9, 3), 0xb7ee9af3667a2fad);
    start = now_ns();
    measure("halftri-9-side-5", 64, start, halftri(9, 5), 0x4e9bf6c23111a4ee);
    start = now_ns();
    measure("halftri-9-side-11", 64, start, halftri(9, 11), 0xe1839a3fb5bbbeda);
    start = now_ns();
    measure("halftri-14-side-2", 64, start, halftri(14, 2), 0x828b40199c66223d);
    start = now_ns();
    measure("halftri-14-side-3", 64, start, halftri(14, 3), 0xfa077b8d3ae5a43f);
    start = now_ns();
    measure("halftri-14-side-5", 64, start, halftri(14, 5), 0x06e80033e526a28a);
    start = now_ns();
    measure("halftri-14-side-11", 64, start, halftri(14, 11), 0x80f6f4ddaf0320fc);
    start = now_ns();
    measure("halftri-20-side-2", 64, start, halftri(20, 2), 0x4cd11b2c3b6244f8);
    start = now_ns();
    measure("halftri-20-side-3", 64, start, halftri(20, 3), 0x3e8e2963dc52c8f4);
    start = now_ns();
    measure("halftri-20-side-5", 64, start, halftri(20, 5), 0x5f55fa8629026aae);
    start = now_ns();
    measure("halftri-20-side-11", 64, start, halftri(20, 11), 0x8e7a66a865b3590a);
}
