#define _POSIX_C_SOURCE 200809L
#include "octets.h"
#include "../timer.h"

static uint64_t absorb(uint64_t h, const uint8_t *s, size_t n) {
    for (size_t i = 0; i < n; ++i) h = fold(h, s[i]);
    return h;
}

static uint64_t round_trip(int hex) {
    uint8_t raw[64], encoded[128], decoded[64];
    for (unsigned j = 0; j < 64; ++j) raw[j] = 71*j + 11;
    uint64_t h = 1;
    for (size_t i = 0; i < 2048; ++i) {
        size_t n = i%65, size = hex ? 2*n : 4*((n+2)/3);
        raw[0] = i;
        if (hex) {
            check(hex_encode(raw, n, encoded, size), "hex encode");
            check(hex_decode(encoded, size, decoded, n), "hex decode");
        } else {
            check(base64_encode(raw, n, encoded, size), "base64 encode");
            check(base64_decode(encoded, size, decoded, n), "base64 decode");
        }
        h = absorb(absorb(fold(h, n), encoded, size), decoded, n);
    }
    return h;
}

static uint64_t uppercase(void) {
    uint8_t text[32], out[16];
    memset(text, 'b', sizeof text);
    uint64_t h = 1;
    for (size_t i = 0; i < 8192; ++i) {
        size_t pos = i%32;
        text[pos] = i%3 ? 'F' : 'f';
        int ok = hex_decode(text, 32, out, 16);
        check(ok == !(i%3), "lowercase hex only");
        h = absorb(fold(h, ok), out, 16);
        text[pos] = 'b';
    }
    return h;
}

static uint64_t padding(int pad_bits) {
    uint8_t text[] = "/////w==", out[4];
    uint64_t h = 1;
    for (size_t i = 0; i < 8192; ++i) {
        if (pad_bits) text[5] = "wxyz"[i%4];
        else text[6] = i%3 ? 'A' : '=';
        int ok = base64_decode(text, 8, out, 4);
        check(ok == !(i % (pad_bits ? 4 : 3)), "base64 canonical padding");
        h = absorb(fold(h, ok), out, 4);
    }
    return h;
}

static uint64_t capacity(void) {
    uint8_t raw[16] = {0}, text[25];
    uint64_t h = 1;
    for (size_t i = 0; i < 8192; ++i) {
        raw[0] = i;
        memset(text, 165, sizeof text);
        int ok = base64_encode(raw, 16, text, 23+i%3);
        check(ok == (i%3 == 1) && text[24] == 165, "base64 exact size");
        h = absorb(fold(h, ok), text, sizeof text);
    }
    return h;
}

static uint64_t offsets(void) {
    static const uint8_t text[] = {65, 194, 162, 226, 130, 172, 240, 159, 140, 141};
    uint64_t h = 1;
    for (size_t i = 0; i < 32768; ++i) {
        uint32_t value;
        size_t width = read_scalar(text, sizeof text, i%11, &value);
        h = fold(fold(h, width), value);
    }
    return h;
}

static uint64_t scalars(uint8_t lead) {
    uint8_t text[4] = {lead, 128, 128, 128};
    uint64_t h = 1;
    for (size_t i = 0; i < 32768; ++i) {
        text[1] = 128 + i%64;
        text[2] = 128 + (i/64)%64;
        uint32_t value;
        size_t width = read_scalar(text, 4, 0, &value);
        int valid = lead == 0xe0 ? text[1] >= 160 : text[1] < (lead == 0xed ? 160 : 144);
        check(width == (valid ? (lead == 0xf4 ? 4 : 3) : 0), "scalar boundary");
        h = fold(fold(h, width), value);
    }
    return h;
}

static uint64_t stray(void) {
    uint8_t text[128];
    memset(text, 'a', sizeof text);
    uint64_t h = 1;
    for (size_t i = 0; i < 4096; ++i) {
        size_t pos = 37*i % 128;
        text[pos] = 128 + i%64;
        size_t count = scalar_count(text, i%129);
        check(count == (pos < i%129 ? SIZE_MAX : i%129), "stray continuation");
        h = fold(h, count);
        text[pos] = 'a';
    }
    return h;
}

static uint64_t order(void) {
    uint8_t a[128], b[128];
    memset(a, 128, sizeof a);
    memset(b, 128, sizeof b);
    uint64_t h = 1;
    for (size_t i = 0; i < 8192; ++i) {
        size_t pos = 53*i % 128;
        b[pos] = i;
        h = fold(h, (uint64_t)compare_bytes(a, 128, b, i%129));
        b[pos] = 128;
    }
    return h;
}

static uint64_t affixes(void) {
    uint8_t data[128], pattern[136];
    for (unsigned j = 0; j < 128; ++j) data[j] = j%8;
    for (unsigned j = 0; j < 136; ++j) pattern[j] = j%8;
    uint64_t h = 1;
    for (size_t i = 0; i < 8192; ++i) {
        size_t n = i%137;
        h = fold(h, affix(data, 128, pattern, n, 0));
        h = fold(h, affix(data, 128, pattern, n, 1));
    }
    return h;
}

static uint64_t locations(void) {
    uint8_t data[256];
    for (unsigned j = 0; j < 256; ++j) data[j] = (j*61)%109;
    uint64_t h = 1;
    for (size_t i = 0; i < 4096; ++i) {
        uint8_t key = i%131;
        h = fold(h, locate_byte(data, 256, key, 0));
        h = fold(h, locate_byte(data, 256, key, 1));
        h = fold(h, count_byte(data, 256, key));
    }
    return h;
}

static uint64_t copy(void) {
    uint8_t src[128], dst[128] = {0};
    for (unsigned j = 0; j < 128; ++j) src[j] = 73*j;
    uint64_t h = 1;
    for (size_t i = 0; i < 2048; ++i) {
        size_t n = i%129, cap = 128 - n/2;
        src[0] = i;
        size_t used = copy_bytes(dst, cap, src, n);
        check(used == (n <= cap ? n : 0), "byte copy capacity");
        h = absorb(fold(h, used), dst, 128);
    }
    return h;
}

void bench_octets(void) {
    uint64_t start;
    start = now_ns();
    measure("hex-short", 2048, start, round_trip(1), 0x80abedc881fdaae0);
    start = now_ns();
    measure("base64-short", 2048, start, round_trip(0), 0xfca7a952300b3803);
    start = now_ns();
    measure("hex-uppercase", 8192, start, uppercase(), 0x4a2553293a1a47a6);
    start = now_ns();
    measure("base64-pad-bits", 8192, start, padding(1), 0xe310ff85c2526001);
    start = now_ns();
    measure("base64-padding", 8192, start, padding(0), 0x8472a450593b7916);
    start = now_ns();
    measure("base64-capacity", 8192, start, capacity(), 0xc7effb8d3b5b47ee);
    start = now_ns();
    measure("utf8-offsets", 32768, start, offsets(), 0x5bee0598585f587);
    start = now_ns();
    measure("utf8-overlong", 32768, start, scalars(0xe0), 0x7fc23d4723257001);
    start = now_ns();
    measure("utf8-surrogate", 32768, start, scalars(0xed), 0x3848b07047a29001);
    start = now_ns();
    measure("utf8-maximum", 32768, start, scalars(0xf4), 0xc6e5ee2a52da0001);
    start = now_ns();
    measure("utf8-stray", 4096, start, stray(), 0xacd5df9233b82e4b);
    start = now_ns();
    measure("bytes-order", 8192, start, order(), 0x6a6c5c19e9d80975);
    start = now_ns();
    measure("bytes-affixes", 8192, start, affixes(), 0x8f242d107f47da16);
    start = now_ns();
    measure("bytes-locations", 4096, start, locations(), 0x307cab76bf3d1997);
    start = now_ns();
    measure("bytes-capacity", 2048, start, copy(), 0xc1b88b51751fbd1);
}
