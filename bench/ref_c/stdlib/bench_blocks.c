#define _POSIX_C_SOURCE 200809L
#include "reference.h"
#include "../timer.h"
#include <openssl/evp.h>
#include <openssl/hmac.h>

static uint64_t hashes(const EVP_MD *md, const uint8_t *data, size_t width,
                       unsigned count, unsigned min, unsigned span) {
    uint64_t h = 1;
    uint8_t out[EVP_MAX_MD_SIZE];
    for (unsigned i = 0; i < count; ++i) {
        unsigned size = 0;
        check(EVP_Digest(data, min + i % span, out, &size, md, NULL) && size == width,
              "digest padding");
        for (unsigned j = 0; j < size; ++j) h = fold(h, out[j]);
    }
    return h;
}

static uint64_t prefixed(const uint8_t *data) {
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    uint64_t h = 1;
    uint8_t out[64];
    for (unsigned i = 0; i < 512; ++i) {
        unsigned size = 0;
        check(ctx && EVP_DigestInit_ex(ctx, EVP_sha512(), NULL) == 1 &&
              EVP_DigestUpdate(ctx, data, i % 130) == 1 &&
              EVP_DigestUpdate(ctx, data + 160, 61) == 1 &&
              EVP_DigestFinal_ex(ctx, out, &size) == 1 && size == sizeof out, "SHA-512 prefix");
        for (size_t j = 0; j < size; ++j) h = fold(h, out[j]);
    }
    EVP_MD_CTX_free(ctx);
    return h;
}

static uint64_t keyed(const uint8_t *data, int extract) {
    uint8_t out[32];
    uint64_t h = 1;
    for (unsigned i = 0; i < 512; ++i) {
        unsigned size = 0;
        const uint8_t *msg = extract ? data : data + 131;
        size_t n = extract ? i % 257 : i % 126;
        check(HMAC(EVP_sha256(), data, extract ? 0 : 131, msg, n, out, &size) &&
              size == sizeof out, "HMAC-SHA256");
        for (size_t j = 0; j < size; ++j) h = fold(h, out[j]);
    }
    return h;
}

static uint64_t partial(const uint8_t *data) {
    uint8_t out[65];
    uint64_t h = 1;
    for (int i = 0; i < 128; ++i) {
        extract_expand(data, data + 32, 64, data + 96, i, out, sizeof out);
        for (size_t j = 0; j < sizeof out; ++j) h = fold(h, out[j]);
    }
    return h;
}

static uint64_t fragmented(const uint8_t *data) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 8192; ++i) {
        size_t pos = i % 257;
        uint32_t first = crc32c_update(UINT32_MAX, data, pos);
        uint32_t last = crc32c_update(first, data + pos, 256 - pos);
        h = fold(fold(h, ~first), ~last);
    }
    return h;
}

static uint64_t adler(void) {
    uint8_t msg[5570];
    for (size_t i = 0; i < sizeof msg; ++i) msg[i] = 255 - (i & 15);
    uint64_t h = 1;
    for (unsigned i = 0; i < 256; ++i) {
        size_t pos = 5547 + i % 17;
        uint32_t first = adler_update(1, msg, pos);
        uint32_t last = adler_update(first, msg + pos, sizeof msg - pos);
        h = fold(fold(h, first), last);
    }
    return h;
}

static uint64_t overlap(void) {
    uint8_t msg[270], wire[300], out[270];
    for (size_t i = 0; i < sizeof msg; ++i) msg[i] = i % 3;
    uint64_t h = 1;
    for (unsigned i = 0; i < 512; ++i) {
        size_t n = 127 + i % 144;
        size_t len = pack(msg, n, wire, sizeof wire);
        check(len && unpack(wire, len, out, sizeof out) == n, "LZ77 overlap");
        for (size_t j = 0; j < len; ++j) h = fold(h, wire[j]);
        for (size_t j = 0; j < n; ++j) h = fold(h, out[j]);
    }
    return h;
}

void bench_blocks(void) {
    uint8_t data[256];
    for (size_t i = 0; i < sizeof data; ++i) data[i] = i*37 + 11;
    uint64_t start = now_ns();
    measure("sha256-padding", 1024, start, hashes(EVP_sha256(), data, 32, 1024, 55, 11), 0x2f3da5dd609c944e);
    start = now_ns();
    measure("sha384-padding", 512, start, hashes(EVP_sha384(), data, 48, 512, 111, 19), 0x7dd8fc70347f63b0);
    start = now_ns();
    measure("sha512-prefix", 512, start, prefixed(data), 0x17501dc2c5c6c995);
    start = now_ns();
    measure("blake2s-unkeyed", 1024, start, hashes(EVP_blake2s256(), data, 32, 1024, 0, 66), 0x8f4e83e6f459ccd2);
    start = now_ns();
    measure("hmac-long-key", 512, start, keyed(data, 0), 0x16e5e40c14389857);
    start = now_ns();
    measure("hkdf-no-salt", 512, start, keyed(data, 1), 0x15a81b3ca826b570);
    start = now_ns();
    measure("hkdf-partial", 128, start, partial(data), 0x56bed905484de29);
    start = now_ns();
    measure("crc32c-split", 8192, start, fragmented(data), 0x9062cadaf4715924);
    start = now_ns();
    measure("adler32-split", 256, start, adler(), 0x3fc24aeb712a529);
    start = now_ns();
    measure("lz77-overlap", 512, start, overlap(), 0x6527e271ad78e88e);
}
