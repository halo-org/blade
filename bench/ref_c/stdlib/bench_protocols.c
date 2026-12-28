/* Use libcrypto for operations not covered by the standalone block kernels.
   All keys and input lengths here are fixed, public benchmark fixtures. */
#define _POSIX_C_SOURCE 200809L
#include "reference.h"
#include "../timer.h"
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/kdf.h>

static void hkdf(const EVP_MD *md, const uint8_t *key, int key_size,
                 const uint8_t *salt, const uint8_t *info, int info_size,
                 uint8_t *out, size_t size) {
    EVP_PKEY_CTX *ctx = EVP_PKEY_CTX_new_id(EVP_PKEY_HKDF, NULL);
    size_t n = size;
    check(ctx && EVP_PKEY_derive_init(ctx) == 1 &&
          EVP_PKEY_CTX_set_hkdf_md(ctx, md) == 1 &&
          (salt ? EVP_PKEY_CTX_set1_hkdf_salt(ctx, salt, 32) :
                  EVP_PKEY_CTX_set_hkdf_mode(ctx, EVP_PKEY_HKDEF_MODE_EXPAND_ONLY)) == 1 &&
          EVP_PKEY_CTX_set1_hkdf_key(ctx, key, key_size) == 1 &&
          EVP_PKEY_CTX_add1_hkdf_info(ctx, info, info_size) == 1 &&
          EVP_PKEY_derive(ctx, out, &n) == 1 && n == size, "HKDF");
    EVP_PKEY_CTX_free(ctx);
}

void extract_expand(const uint8_t salt[32], const uint8_t *key, int n,
                    const uint8_t *info, int len, uint8_t *out, size_t size) {
    hkdf(EVP_sha256(), key, n, salt, info, len, out, size);
}

enum operation { mac, expand, pbkdf2 };

static void protocol(const char *name, unsigned count, const EVP_MD *md,
                     enum operation op, uint64_t expected) {
    uint8_t key[64] = {0}, message[32] = {0}, out[256];
    size_t width = op == expand ? 256 : EVP_MD_size(md);
    int key_size = op == expand ? EVP_MD_size(md) : 32;
    if (key_size == 64) for (unsigned i = 0; i < 64; ++i) key[i] = i;
    uint64_t hash = 0, start = now_ns();
    for (unsigned i = 0; i < count; ++i) {
        message[0] = i;
        message[1] = i >> 8;
        if (op == expand) {
            hkdf(md, key, key_size, NULL, message, sizeof message, out, width);
        } else if (op == mac) {
            unsigned n;
            check(HMAC(md, key, key_size, message, sizeof message, out, &n) && n == width, name);
        } else {
            check(PKCS5_PBKDF2_HMAC((const char *)key, key_size, message, sizeof message,
                                    512, md, (int)width, out) == 1, name);
        }
        for (size_t j = 0; j < width; ++j) hash = fold(hash, out[j]);
    }
    measure(name, count, start, hash, expected);
}

/* The stream benchmark uses a fixed 16 KiB record size. Authenticate both
   the length and the monotonically increasing control word on every read. */
enum { bytes = 16384, header = 8, record = header + bytes + 16 };
struct stream {
    uint8_t material[40];
    uint32_t index;
    int finished;
};

static void stream_init(struct stream *s, const uint8_t key[32], const uint8_t salt[32]) {
    static const uint8_t label[] = "Blade/ChaCha20Poly1305/stream/v1";
    *s = (struct stream){0};
    hkdf(EVP_sha256(), key, 32, salt, label, sizeof label - 1, s->material, 40);
}

static int transfer(struct stream *s, uint8_t frame[record], uint8_t data[bytes],
                    int writing, int last) {
    if (s->finished || s->index >= 0x80000000u) return 0;
    uint8_t nonce[12], expected[header];
    memcpy(nonce, s->material + 32, 8);
    if (!writing) last = frame[4] & 1;
    uint32_t control = 2*s->index + last;
    for (unsigned j = 0; j < 4; ++j) {
        expected[j] = bytes >> (8*j);
        expected[j + 4] = nonce[j + 8] = control >> (8*j);
    }
    if (writing) memcpy(frame, expected, header);
    else if (memcmp(frame, expected, header)) return 0;
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    uint8_t *tag = frame + header + bytes;
    uint8_t *dst = writing ? frame + header : data;
    const uint8_t *src = writing ? data : frame + header;
    int n;
    check(ctx && EVP_CipherInit_ex(ctx, EVP_chacha20_poly1305(), NULL,
                                   s->material, nonce, writing) == 1 &&
          EVP_CipherUpdate(ctx, NULL, &n, frame, header) == 1 &&
          EVP_CipherUpdate(ctx, dst, &n, src, bytes) == 1 && n == bytes,
          "stream transform");
    if (!writing) check(EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_AEAD_SET_TAG, 16, tag) == 1,
                        "stream input tag");
    uint8_t tail[EVP_MAX_BLOCK_LENGTH];
    int ok = EVP_CipherFinal_ex(ctx, tail, &n) == 1 && n == 0;
    if (writing && ok) ok = EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_AEAD_GET_TAG, 16, tag) == 1;
    EVP_CIPHER_CTX_free(ctx);
    if (!ok) {
        memset(dst, 0, bytes);
        return 0;
    }
    ++s->index;
    s->finished = last;
    return 1;
}

static void framed(uint8_t data[bytes]) {
    uint8_t key[32] = {0}, salt[32], frame[record], plain[bytes];
    struct stream writer, reader;
    blake2s(key, data, bytes, salt);
    stream_init(&writer, key, salt);
    stream_init(&reader, key, salt);
    uint64_t hash = 0, start = now_ns();
    for (unsigned i = 0; i < 32; ++i) {
        check(transfer(&writer, frame, data, 1, i == 31), "stream seal");
        check(transfer(&reader, frame, plain, 0, 0), "stream open");
        hash = fold(fold(hash, frame[header + bytes + (i & 15)]), plain[511*i]);
    }
    measure("aead-stream", 64*bytes, start, hash, 0x6a058410cf37c1bc);
    check(writer.finished && reader.finished && !memcmp(plain, data, bytes), "stream end");
    check(!transfer(&reader, frame, plain, 0, 0), "read past end");
    stream_init(&reader, key, salt);
    check(!transfer(&reader, frame, plain, 0, 0), "unexpected record number");
    reader.index = 31;
    frame[record - 1] ^= 1;
    check(!transfer(&reader, frame, plain, 0, 0) && !reader.finished, "record tag");
}

static void compressed(const uint8_t data[bytes], int repeat) {
    uint8_t packed[16514], out[bytes];
    uint64_t hash = 0, start = now_ns();
    for (unsigned i = 0; i < 64; ++i) {
        size_t n = pack(data, bytes, packed, sizeof packed);
        check(n > 0, "block pack");
        hash = fold(hash, n + packed[i*251 % n]);
    }
    measure(repeat ? "pack-repeated" : "pack-random", 64*bytes, start, hash,
            repeat ? 0x8cf3648201c432eb : 0x72d34714f90fe5b1);
    size_t n = pack(data, bytes, packed, sizeof packed);
    check(n > 0, "block input");
    hash = 0;
    start = now_ns();
    for (unsigned i = 0; i < 128; ++i) {
        size_t size = unpack(packed, n, out, bytes);
        check(size == bytes, "block unpack");
        hash = fold(hash, size + out[i*127]);
    }
    measure(repeat ? "unpack-repeated" : "unpack-random", 128*bytes, start, hash,
            repeat ? 0xf3f71f84cac0bc : 0x249ec9ccded64f73);
    check(!memcmp(data, out, bytes), "block round trip");
}

static void test_protocols(void) {
    /* RFC 5869 test case 1 starts expansion from this PRK. */
    static const uint8_t prk[] =
        "077709362c2e32df0ddc3f0dc47bba6390b6c73bb50f9c3122ec844ad7c2b3e5";
    static const uint8_t okm[] =
        "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865";
    uint8_t key[32], info[10], expected[42], actual[42];
    check(hex_decode(prk, sizeof prk - 1, key, 32) &&
          hex_decode(okm, sizeof okm - 1, expected, 42), "HKDF vector");
    for (unsigned i = 0; i < sizeof info; ++i) info[i] = 0xf0 + i;
    hkdf(EVP_sha256(), key, 32, NULL, info, 10, actual, 42);
    check(!memcmp(actual, expected, 42), "HKDF expansion");

    static const uint8_t single[] = "120fb6cffcf8b32c43e7225256c4f837a86548c9";
    check(hex_decode(single, sizeof single - 1, expected, 20) &&
          PKCS5_PBKDF2_HMAC("password", 8, (const uint8_t *)"salt", 4, 1,
                            EVP_sha256(), 20, actual) == 1 &&
          !memcmp(actual, expected, 20), "PBKDF2 vector");
}

void bench_protocols(void) {
    test_protocols();
    protocol("hmac-sha256-32B", 16384, EVP_sha256(), mac, 0xd81b8ca3dc0c1f60);
    protocol("hkdf-expand-sha256-256B", 2048, EVP_sha256(), expand, 0xf6620675a6a9da09);
    protocol("pbkdf2-sha256-512", 32, EVP_sha256(), pbkdf2, 0x34a76316f2bc6ccd);
    protocol("hmac-sha512-32B", 8192, EVP_sha512(), mac, 0x3ab57e5614a61383);
    protocol("hkdf-expand-sha512-256B", 2048, EVP_sha512(), expand, 0x92f4df89a8d87906);

    uint8_t data[bytes];
    uint64_t seed = 42;
    for (size_t i = 0; i < sizeof data; ++i) {
        seed = 1664525*seed + 1013904223;
        data[i] = seed >> 24;
    }
    /* crypto.blade mutates byte zero in earlier workloads. */
    data[0] = 31;
    framed(data);
    data[0] = 255;
    compressed(data, 0);
    for (size_t i = 257; i < bytes; ++i) data[i] = data[i % 257];
    compressed(data, 1);
}
