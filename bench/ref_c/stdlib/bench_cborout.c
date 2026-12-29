#define _POSIX_C_SOURCE 200809L
#include "cborout.h"
#include "../timer.h"

static uint64_t scalars(unsigned major, uint64_t base, size_t room) {
    uint64_t h = 1;
    uint8_t data[264], dst[268];
    for (unsigned j = 0; j < sizeof data; ++j)
        data[j] = major == 3 ? 'a'+j%26 : 137*j;
    for (unsigned i = 0; i < 2048; ++i) {
        uint64_t arg = base + i%16;
        memset(dst, 165, sizeof dst);
        size_t n = put_scalar(major, arg, data, dst, room+(i/16)%12);
        h = fold(h, n ? 1 : 3);
        if (!n) {
            check(dst[0] == 165, "partial CBOR header");
            n = put_scalar(major, arg, data, dst, sizeof dst);
        }
        check(n != 0, "CBOR retry");
        h = fold(h, n);
        for (size_t j = 0; j < sizeof dst; ++j) h = fold(h, dst[j]);
    }
    return h;
}

void bench_cborout(void) {
    uint64_t start;
    start = now_ns();
    measure("cbor-uint-inline", 2048, start, scalars(0, UINT64_C(16), 0), 0x71ade93c2bb4b0f1);
    start = now_ns();
    measure("cbor-uint-byte", 2048, start, scalars(0, UINT64_C(248), 0), 0x5e9dc4550e79ece1);
    start = now_ns();
    measure("cbor-uint-word", 2048, start, scalars(0, UINT64_C(65528), 0), 0x2f08b22c2e7fc7d1);
    start = now_ns();
    measure("cbor-uint-dword", 2048, start, scalars(0, UINT64_C(4294967288), 0), 0x7297a7ae3896af51);
    start = now_ns();
    measure("cbor-uint-max", 2048, start, scalars(0, UINT64_C(18446744073709551600), 0), 0xa027abe88cf703c1);
    start = now_ns();
    measure("cbor-neg-inline", 2048, start, scalars(1, UINT64_C(16), 0), 0xdc1984a64911a5f1);
    start = now_ns();
    measure("cbor-neg-byte", 2048, start, scalars(1, UINT64_C(248), 0), 0xe297f19e092b46e1);
    start = now_ns();
    measure("cbor-neg-word", 2048, start, scalars(1, UINT64_C(65528), 0), 0x5c4876f4c9c8db91);
    start = now_ns();
    measure("cbor-neg-dword", 2048, start, scalars(1, UINT64_C(4294967288), 0), 0x295eaed943f7b111);
    start = now_ns();
    measure("cbor-neg-max", 2048, start, scalars(1, UINT64_C(18446744073709551600), 0), 0xee76b41b9bd1b5c1);
    start = now_ns();
    measure("cbor-bytes-empty", 2048, start, scalars(2, UINT64_C(0), 0), 0x6f98ee58d77945b9);
    start = now_ns();
    measure("cbor-bytes-inline", 2048, start, scalars(2, UINT64_C(16), 16), 0x299c5cffe8679a9);
    start = now_ns();
    measure("cbor-bytes-byte", 2048, start, scalars(2, UINT64_C(248), 248), 0x303c46d85476f927);
    start = now_ns();
    measure("cbor-ascii-empty", 2048, start, scalars(3, UINT64_C(0), 0), 0xd48857a6d8295c61);
    start = now_ns();
    measure("cbor-ascii-inline", 2048, start, scalars(3, UINT64_C(16), 16), 0xfccfe31be43faf69);
    start = now_ns();
    measure("cbor-ascii-byte", 2048, start, scalars(3, UINT64_C(248), 248), 0xd15d7d7af15b6af3);
}
