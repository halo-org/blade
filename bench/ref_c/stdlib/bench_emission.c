#define _POSIX_C_SOURCE 200809L
#include "emission.h"
#include "../timer.h"

/* Vary capacity independently of whether the array already has a value.
   Retry failures as quoted strings to make rejected numbers observable. */
static uint64_t arrays(int numeric, const char *raw) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 1024; ++i) {
        uint8_t buf[128];
        memset(buf, 165, sizeof buf);
        int comma = i % 2;
        size_t pos = comma ? 6 : 1;
        memcpy(buf, "[false", pos);
        size_t n = array_item(buf+pos, (i/2)%64, comma, numeric, raw);
        h = fold(h, n);
        if (!n) n = array_item(buf+pos, 116, comma, 0, raw);
        check(n && n <= 116, "array item retry");
        pos += n;
        buf[pos++] = ']';
        h = fold(h, pos);
        for (unsigned j = 0; j < sizeof buf; ++j) h = fold(h, buf[j]);
    }
    return h;
}

void bench_emission(void) {
    uint64_t start;
    start = now_ns();
    measure("json-out-negative", 1024, start, arrays(1, "-0"), 0x6e5e3710d949c981);
    start = now_ns();
    measure("json-out-fraction", 1024, start, arrays(1, "0.00230"), 0x5618adbdc9549d01);
    start = now_ns();
    measure("json-out-exponent", 1024, start, arrays(1, "-12.7E+09"), 0x81ee1967ffb05181);
    start = now_ns();
    measure("json-out-wide", 1024, start, arrays(1, "18446744073709551616"), 0xc1b0d72153f60e21);
    start = now_ns();
    measure("json-out-bad-zero", 1024, start, arrays(1, "01"), 0x1943cdbe9a60001);
    start = now_ns();
    measure("json-out-bad-dot", 1024, start, arrays(1, "1."), 0xb177fab510dc5001);
    start = now_ns();
    measure("json-out-bad-exp", 1024, start, arrays(1, "-4e+"), 0x80d202d5e28b7001);
    start = now_ns();
    measure("json-out-bad-sign", 1024, start, arrays(1, "+1"), 0x66489a9d0a450001);
    start = now_ns();
    measure("json-out-empty", 1024, start, arrays(0, ""), 0xb640d0d4edfd8521);
    start = now_ns();
    measure("json-out-quote", 1024, start, arrays(0, "a\"z"), 0x5928e735493f5be1);
    start = now_ns();
    measure("json-out-path", 1024, start, arrays(0, "x\\y/z"), 0x6b67a91f9f458401);
    start = now_ns();
    measure("json-out-controls", 1024, start, arrays(0, "a\nb\nc"), 0x72192e3145d39101);
    start = now_ns();
    measure("json-out-literal", 1024, start, arrays(0, "false"), 0x530d2c970aa29401);
    start = now_ns();
    measure("json-out-symbols", 1024, start, arrays(0, "{}<>&[];,"), 0x213becdbbd990c81);
}
