#define _POSIX_C_SOURCE 200809L
#include "mapkeys.h"
#include "../timer.h"

static uint64_t mapkeys(unsigned x, unsigned y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 256; ++i) h = paired_keys(h, i, x, y);
    return h;
}

void bench_mapkeys(void) {
    uint64_t start;
    start = now_ns();
    measure("cbor-key-1-inc", 256, start, mapkeys(1, 0), 0x8aa5b12323f800bd);
    start = now_ns();
    measure("cbor-key-1-dec", 256, start, mapkeys(1, 1), 0xe698f9ee4699cc99);
    start = now_ns();
    measure("cbor-key-1-tie", 256, start, mapkeys(1, 2), 0xf3ed8c34947e7da1);
    start = now_ns();
    measure("cbor-key-1-long", 256, start, mapkeys(1, 3), 0x752f66c4c7baab17);
    start = now_ns();
    measure("cbor-key-23-inc", 256, start, mapkeys(23, 0), 0x9184919d77477ef3);
    start = now_ns();
    measure("cbor-key-23-dec", 256, start, mapkeys(23, 1), 0x56dc0cc61df97aa3);
    start = now_ns();
    measure("cbor-key-23-tie", 256, start, mapkeys(23, 2), 0xe7e87f2af9b8d5fb);
    start = now_ns();
    measure("cbor-key-23-long", 256, start, mapkeys(23, 3), 0x588a9994a0913c5f);
    start = now_ns();
    measure("cbor-key-24-inc", 256, start, mapkeys(24, 0), 0x7cab5481637b6ddb);
    start = now_ns();
    measure("cbor-key-24-dec", 256, start, mapkeys(24, 1), 0x3432e034de867f2b);
    start = now_ns();
    measure("cbor-key-24-tie", 256, start, mapkeys(24, 2), 0x585624f4623ffdeb);
    start = now_ns();
    measure("cbor-key-24-long", 256, start, mapkeys(24, 3), 0xe956f6baf41550fb);
    start = now_ns();
    measure("cbor-key-64-inc", 256, start, mapkeys(64, 0), 0x1fb0416490e7b5d);
    start = now_ns();
    measure("cbor-key-64-dec", 256, start, mapkeys(64, 1), 0x3bf44d905f964a35);
    start = now_ns();
    measure("cbor-key-64-tie", 256, start, mapkeys(64, 2), 0x194b2bd84974a7ed);
    start = now_ns();
    measure("cbor-key-64-long", 256, start, mapkeys(64, 3), 0x3796f96e10f1469f);
}
