#define _POSIX_C_SOURCE 200809L
#include "numbers.h"
#include "../timer.h"

static uint64_t prefixes(const char *text, size_t width, enum notation kind) {
    uint64_t h = 1;
    for (size_t i = 0; i < 16384; ++i) {
        size_t n = 1 + i % width + (kind == signed_decimal);
        struct number x = read_number((const uint8_t *)text, n, kind);
        check(x.ok, "integer prefix");
        h = fold(h, x.bits);
    }
    return h;
}

static uint64_t limits(enum notation kind) {
    uint8_t text[20];
    memcpy(text, kind == signed_decimal ? "-9223372036854775808" : "18446744073709551615", 20);
    uint64_t h = 1;
    for (size_t i = 0; i < 16384; ++i) {
        unsigned skip = kind == signed_decimal && i % 20 >= 10;
        unsigned max = kind == signed_decimal ? 8-skip : 5;
        text[19] = '0' + i%10;
        struct number x = read_number(text+skip, 20-skip, kind);
        check(x.ok == (i%10 <= max) && (x.ok || !x.bits), "decimal cutoff");
        h = fold(fold(h, x.ok), x.bits);
    }
    return h;
}

static uint64_t invalid_hex(void) {
    uint8_t text[] = "fedcba9876543210";
    uint64_t h = 1;
    for (size_t i = 0; i < 16384; ++i) {
        text[i%16] = i%2 ? 'g' : ':';
        struct number x = read_number(text, 16, hexadecimal);
        check(!x.ok && !x.bits, "bad hex digit");
        h = fold(h, x.bits + text[i%16]);
        text[i%16] = 'F';
    }
    return h;
}

static uint64_t format(enum notation kind, int round_trip) {
    uint8_t text[20];
    uint64_t h = 1;
    for (size_t i = 0; i < 16384; ++i) {
        uint64_t bits = i * UINT64_C(0x9e3779b97f4a7c15);
        if (!round_trip) bits >>= i%64;
        if (kind == signed_decimal && i%2) bits = -bits;
        size_t n = write_number(text, sizeof text, bits, kind);
        check(n, "integer width");
        h = fold(h, n);
        if (round_trip) {
            struct number x = read_number(text, n, kind);
            check(x.ok && x.bits == bits, "integer round trip");
            h = fold(h, x.bits);
        } else {
            for (size_t j = 0; j < n; ++j) h = fold(h, text[j]);
        }
    }
    return h;
}

static uint64_t capacity(void) {
    uint8_t text[21] = {0};
    uint64_t h = 1;
    for (size_t i = 0; i < 16384; ++i) {
        size_t n = write_number(text, 19+i%3, UINT64_MAX-i, decimal);
        check(n == (i%3 ? 20 : 0) && !text[20], "decimal capacity");
        h = fold(h, n);
        for (size_t j = 0; j < sizeof text; ++j) h = fold(h, text[j]);
    }
    return h;
}

void bench_numbers(void) {
    uint64_t start;
    start = now_ns();
    measure("u64-prefixes", 16384, start,
            prefixes("18446744073709551615", 20, decimal), 0xc4efa17f8d7d2db3);
    start = now_ns();
    measure("i64-prefixes", 16384, start,
            prefixes("-9223372036854775808", 19, signed_decimal), 0x58a534c42837e1af);
    start = now_ns();
    measure("hex-mixed-case", 16384, start,
            prefixes("FeDcBa9876543210", 16, hexadecimal), 0x778c0cf352f18001);
    start = now_ns();
    measure("u64-cutoff", 16384, start, limits(decimal), 0x57280e15d77e9d85);
    start = now_ns();
    measure("i64-cutoff", 16384, start, limits(signed_decimal), 0x433aad636074bbb0);
    start = now_ns();
    measure("hex-invalid-digit", 16384, start, invalid_hex(), 0xa73d60d8ce44001);
    start = now_ns();
    measure("u64-format", 16384, start, format(decimal, 0), 0x6ab21ab1e5396b0);
    start = now_ns();
    measure("i64-format", 16384, start, format(signed_decimal, 0), 0x9d119e982e693beb);
    start = now_ns();
    measure("hex-format", 16384, start, format(hexadecimal, 0), 0xfe973205e09d09d0);
    start = now_ns();
    measure("u64-capacity", 16384, start, capacity(), 0xb6ecc62a9e600877);
    start = now_ns();
    measure("i64-round-trip", 16384, start, format(signed_decimal, 1), 0xe94b7b31137c7e0a);
    start = now_ns();
    measure("hex-round-trip", 16384, start, format(hexadecimal, 1), 0x4c5d1d4f4281c270);
}
