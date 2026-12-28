/* Interoperability fixtures only. All inputs, including keys, are public. */
#define _POSIX_C_SOURCE 200809L
#include "reference.h"
#include "../timer.h"
#include <openssl/evp.h>

static uint64_t absorb(uint64_t h, const uint8_t *data, size_t n) {
    for (size_t i = 0; i < n; ++i) h = fold(h, data[i]);
    return h;
}

static uint64_t stream(const uint8_t *data) {
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    uint8_t out[81], iv[16] = {1};
    uint64_t h = 1;
    for (unsigned i = 0; i < 1024; ++i) {
        int n = 63 + i % 3, used, tail;
        iv[4] = i;
        iv[5] = i >> 8;
        check(ctx && EVP_EncryptInit_ex(ctx, EVP_chacha20(), NULL, data + 128, iv) == 1 &&
              EVP_EncryptUpdate(ctx, out, &used, data + 64, n) == 1 && used == n &&
              EVP_EncryptFinal_ex(ctx, out + used, &tail) == 1 && !tail, "ChaCha20 tail");
        h = absorb(h, out, n);
    }
    EVP_CIPHER_CTX_free(ctx);
    return h;
}

static void encrypt(EVP_CIPHER_CTX *ctx, const uint8_t *key, const uint8_t *nonce,
                    const uint8_t *aad, int len, const uint8_t *plain, int n,
                    uint8_t *out, uint8_t tag[16]) {
    int used, tail;
    check(ctx && EVP_EncryptInit_ex(ctx, EVP_chacha20_poly1305(), NULL, key, nonce) == 1 &&
          EVP_EncryptUpdate(ctx, NULL, &used, aad, len) == 1 &&
          EVP_EncryptUpdate(ctx, out, &used, plain, n) == 1 && used == n &&
          EVP_EncryptFinal_ex(ctx, out + used, &tail) == 1 && !tail &&
          EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_AEAD_GET_TAG, 16, tag) == 1, "AEAD seal");
}

static uint64_t record(const uint8_t *data) {
    EVP_CIPHER_CTX *enc = EVP_CIPHER_CTX_new(), *dec = EVP_CIPHER_CTX_new();
    uint8_t cipher[81], plain[81], tag[16], nonce[12] = {0};
    uint64_t h = 1;
    for (int i = 0; i < 256; ++i) {
        int n = i % 66, len = i % 18, used, tail;
        nonce[0] = i;
        encrypt(enc, data, nonce, data + 32, len, data + 64, n, cipher, tag);
        check(dec && EVP_DecryptInit_ex(dec, EVP_chacha20_poly1305(), NULL, data, nonce) == 1 &&
              EVP_DecryptUpdate(dec, NULL, &used, data + 32, len) == 1 &&
              EVP_DecryptUpdate(dec, plain, &used, cipher, n) == 1 && used == n &&
              EVP_CIPHER_CTX_ctrl(dec, EVP_CTRL_AEAD_SET_TAG, 16, tag) == 1 &&
              EVP_DecryptFinal_ex(dec, plain + used, &tail) == 1 && !tail, "AEAD open");
        h = absorb(absorb(h, tag, sizeof tag), plain, n);
    }
    EVP_CIPHER_CTX_free(enc);
    EVP_CIPHER_CTX_free(dec);
    return h;
}

static EVP_PKEY *fixture_key(int kind, const uint8_t seed[32], uint8_t pub[32]) {
    EVP_PKEY *key = EVP_PKEY_new_raw_private_key(kind, NULL, seed, 32);
    size_t size = 32;
    check(key && EVP_PKEY_get_raw_public_key(key, pub, &size) == 1 && size == 32, "public key");
    return key;
}

static uint64_t empty_message(const uint8_t *data) {
    uint8_t pub[32], sig[64];
    uint64_t h = 1;
    for (unsigned i = 0; i < 2; ++i) {
        EVP_PKEY *key = fixture_key(EVP_PKEY_ED25519, data + i, pub);
        EVP_PKEY *peer = EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, NULL, pub, 32);
        EVP_MD_CTX *ctx = EVP_MD_CTX_new();
        size_t len = sizeof sig;
        check(ctx && peer && EVP_DigestSignInit(ctx, NULL, NULL, NULL, key) == 1 &&
              EVP_DigestSign(ctx, sig, &len, data, 0) == 1 && len == sizeof sig &&
              EVP_DigestVerifyInit(ctx, NULL, NULL, NULL, peer) == 1 &&
              EVP_DigestVerify(ctx, sig, len, data, 0) == 1, "empty signed message");
        h = absorb(absorb(h, pub, sizeof pub), sig, len);
        EVP_MD_CTX_free(ctx);
        EVP_PKEY_free(peer);
        EVP_PKEY_free(key);
    }
    return h;
}

static void shared(EVP_PKEY *key, EVP_PKEY *peer, uint8_t out[32]) {
    EVP_PKEY_CTX *ctx = EVP_PKEY_CTX_new(key, NULL);
    size_t size = 32;
    check(ctx && EVP_PKEY_derive_init(ctx) == 1 && EVP_PKEY_derive_set_peer(ctx, peer) == 1 &&
          EVP_PKEY_derive(ctx, out, &size) == 1 && size == 32, "Noise shared secret");
    EVP_PKEY_CTX_free(ctx);
}

static void mix_hash(uint8_t hash[32], const uint8_t *data, size_t n) {
    uint8_t input[64];
    unsigned size;
    check(n <= 32, "Noise transcript width");
    memcpy(input, hash, 32);
    memcpy(input + 32, data, n);
    check(EVP_Digest(input, 32+n, hash, &size, EVP_sha256(), NULL) == 1 && size == 32,
          "Noise transcript");
}

/* Only the fixed initiator flight of Noise KK, with an empty payload.
   The checksum covers the public ephemeral and the authentication tag. */
static uint64_t first_flight(const uint8_t *data) {
    static const uint8_t protocol[] = "Noise_KK_25519_ChaChaPoly_SHA256";
    uint8_t remote[32], local[32], wire[48], nonce[12] = {0}, empty[16] = {0};
    EVP_PKEY_free(fixture_key(EVP_PKEY_X25519, data + 32, remote));
    EVP_PKEY *peer = EVP_PKEY_new_raw_public_key(EVP_PKEY_X25519, NULL, remote, 32);
    check(peer != NULL, "Noise peer");
    uint64_t h = 1;
    for (unsigned i = 0; i < 4; ++i) {
        uint8_t hash[32], dh[32], first[64], second[64];
        EVP_PKEY *key = fixture_key(EVP_PKEY_X25519, data, local);
        EVP_PKEY *ephemeral = fixture_key(EVP_PKEY_X25519, data + 96 + i, wire);
        shared(key, peer, dh);
        check(memcmp(local, remote, 32) && memcmp(wire, local, 32) && memcmp(wire, remote, 32),
              "Noise distinct public fixtures");
        memcpy(hash, protocol, 32);
        mix_hash(hash, data + 64, 32);
        mix_hash(hash, local, 32);
        mix_hash(hash, remote, 32);
        mix_hash(hash, wire, 32);
        shared(ephemeral, peer, dh);
        extract_expand(protocol, dh, 32, empty, 0, first, sizeof first);
        shared(key, peer, dh);
        extract_expand(first, dh, 32, empty, 0, second, sizeof second);
        EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
        encrypt(ctx, second + 32, nonce, hash, sizeof hash, data, 0, empty, wire + 32);
        mix_hash(hash, wire + 32, 16);
        h = absorb(h, wire, sizeof wire);
        EVP_CIPHER_CTX_free(ctx);
        EVP_PKEY_free(ephemeral);
        EVP_PKEY_free(key);
    }
    EVP_PKEY_free(peer);
    return h;
}

void bench_messages(void) {
    uint8_t data[256];
    for (size_t i = 0; i < sizeof data; ++i) data[i] = i*37 + 11;
    uint64_t start = now_ns();
    measure("chacha20-tail", 1024, start, stream(data), 0x4ebb1ea6919281ce);
    start = now_ns();
    measure("aead-short", 256, start, record(data), 0xf0c3dcf059692db4);
    start = now_ns();
    measure("ed25519-empty", 2, start, empty_message(data), 0x8f323508c7cd98a3);
    start = now_ns();
    measure("noise-first", 4, start, first_flight(data), 0x44a42cea08bc2085);
}

static uint64_t signatures(const uint8_t *data, int alter) {
    uint64_t h = 1;
    uint8_t pub[32], sig[64];
    for (unsigned i = 0; i < 2; ++i) {
        EVP_PKEY *key = fixture_key(EVP_PKEY_ED25519, data+i, pub);
        EVP_PKEY *peer = EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, NULL, pub, 32);
        EVP_MD_CTX *ctx = EVP_MD_CTX_new();
        size_t len = sizeof sig;
        check(peer && ctx && EVP_DigestSignInit(ctx, NULL, NULL, NULL, key) == 1 &&
              EVP_DigestSign(ctx, sig, &len, data+64, 127+i) == 1 && len == sizeof sig,
              "sign public fixture");
        if (alter) sig[8+32*i] ^= 1;
        check(EVP_DigestVerifyInit(ctx, NULL, NULL, NULL, peer) == 1 &&
              EVP_DigestVerify(ctx, sig, len, data+64, 127+i) == !alter, "signature decision");
        h = absorb(absorb(h, pub, sizeof pub), sig, len);
        EVP_MD_CTX_free(ctx);
        EVP_PKEY_free(peer);
        EVP_PKEY_free(key);
    }
    return h;
}

static EVP_PKEY *public_key(const uint8_t raw[32]) {
    EVP_PKEY *key = EVP_PKEY_new_raw_public_key(EVP_PKEY_X25519, NULL, raw, 32);
    check(key != NULL, "X25519 public fixture");
    return key;
}

static uint64_t agreement(const uint8_t *data) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 4; ++i) {
        uint8_t a[32], b[32], x[32], y[32];
        EVP_PKEY *first = fixture_key(EVP_PKEY_X25519, data+i, a);
        EVP_PKEY *second = fixture_key(EVP_PKEY_X25519, data+64+i, b);
        EVP_PKEY *pa = public_key(a), *pb = public_key(b);
        shared(first, pb, x);
        shared(second, pa, y);
        check(!memcmp(x, y, 32), "X25519 agreement");
        h = absorb(absorb(absorb(h, a, 32), b, 32), x, 32);
        EVP_PKEY_free(first);
        EVP_PKEY_free(second);
        EVP_PKEY_free(pa);
        EVP_PKEY_free(pb);
    }
    return h;
}

/* Fixed KK profile. Each participant computes its own transcript, chained
   keys and transport keys using OpenSSL. No payload in either flight. */
struct transcript { uint8_t chain[32], hash[32]; };

static void begin(struct transcript *s, const uint8_t *prologue,
                  const uint8_t *initiator, const uint8_t *responder) {
    static const uint8_t protocol[] = "Noise_KK_25519_ChaChaPoly_SHA256";
    memcpy(s->hash, protocol, 32);
    memcpy(s->chain, protocol, 32);
    mix_hash(s->hash, prologue, 32);
    mix_hash(s->hash, initiator, 32);
    mix_hash(s->hash, responder, 32);
}

static void flight(struct transcript *s, const uint8_t *ephemeral,
                   EVP_PKEY *local1, EVP_PKEY *peer1, EVP_PKEY *local2, EVP_PKEY *peer2,
                   uint8_t tag[16]) {
    uint8_t dh[32], tmp[64], zero[16] = {0};
    mix_hash(s->hash, ephemeral, 32);
    shared(local1, peer1, dh);
    extract_expand(s->chain, dh, 32, zero, 0, tmp, 64);
    memcpy(s->chain, tmp, 32);
    shared(local2, peer2, dh);
    extract_expand(s->chain, dh, 32, zero, 0, tmp, 64);
    memcpy(s->chain, tmp, 32);
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    encrypt(ctx, tmp+32, zero, s->hash, 32, zero, 0, zero, tag);
    EVP_CIPHER_CTX_free(ctx);
    mix_hash(s->hash, tag, 16);
}

/* Only the first record in each direction, so both nonce counters are zero. */
static int transport(const uint8_t *send, const uint8_t *recv, const uint8_t *message,
                     uint8_t plain[32], uint8_t wire[48], int alter) {
    uint8_t nonce[12] = {0}, scratch[48];
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    encrypt(ctx, send, nonce, nonce, 0, message, 32, wire, wire+32);
    if (alter) wire[33] ^= 128;
    int n = 0, tail;
    check(EVP_DecryptInit_ex(ctx, EVP_chacha20_poly1305(), NULL, recv, nonce) == 1 &&
          EVP_DecryptUpdate(ctx, scratch, &n, wire, 32) == 1 && n == 32 &&
          EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_AEAD_SET_TAG, 16, wire+32) == 1, "read record");
    int ok = EVP_DecryptFinal_ex(ctx, scratch+n, &tail);
    EVP_CIPHER_CTX_free(ctx);
    if (ok == 1) {
        check(!tail, "record size");
        memcpy(plain, scratch, 32);
    } else memset(plain, 0, 32);
    return ok;
}

static uint64_t session(const uint8_t *data, unsigned mode) {
    uint8_t a[32], b[32], ea[32], eb[32], wire[48], tag[16], plain[32], zero[32] = {0};
    EVP_PKEY *alice = fixture_key(EVP_PKEY_X25519, data, a);
    EVP_PKEY *bob = fixture_key(EVP_PKEY_X25519, data+32, b);
    EVP_PKEY *pa = public_key(a), *pb = public_key(b);
    uint64_t h = 1;
    for (unsigned i = 0; i < 2; ++i) {
        EVP_PKEY *e = fixture_key(EVP_PKEY_X25519, data+96+i, ea);
        EVP_PKEY *f = fixture_key(EVP_PKEY_X25519, data+144+i, eb);
        EVP_PKEY *pe = public_key(ea), *pf = public_key(eb);
        struct transcript first, second;
        begin(&first, data+64, a, b);
        begin(&second, data+64, a, b);
        memcpy(wire, ea, 32);
        flight(&first, ea, e, pb, alice, pb, wire+32);
        flight(&second, ea, bob, pe, bob, pa, tag);
        check(!memcmp(wire+32, tag, 16), "KK first flight");
        h = absorb(h, wire, 48);
        memcpy(wire, eb, 32);
        flight(&second, eb, f, pe, f, pa, wire+32);
        if (mode == 1) wire[47] ^= 1;
        h = absorb(h, wire, 48);
        flight(&first, eb, e, pf, alice, pf, tag);
        check((memcmp(tag, wire+32, 16) != 0) == (mode == 1), "KK reply");
        uint8_t left[64], right[64];
        extract_expand(first.chain, zero, 0, zero, 0, left, 64);
        extract_expand(second.chain, zero, 0, zero, 0, right, 64);
        if (mode != 1) {
            const uint8_t *request = data+192+i;
            check(transport(left, right, request, plain, wire, mode == 2) == (mode == 0),
                  "KK request");
            h = absorb(h, wire, 48);
            if (mode == 0) {
                check(!memcmp(plain, request, 32), "KK plaintext");
                check(transport(right+32, left+32, plain, plain, wire, 0) == 1 &&
                      !memcmp(plain, request, 32), "KK echo");
                h = absorb(h, wire, 48);
            } else check(!memcmp(plain, zero, 32), "no unauthenticated plaintext");
        }
        EVP_PKEY_free(pe);
        EVP_PKEY_free(pf);
        EVP_PKEY_free(e);
        EVP_PKEY_free(f);
    }
    EVP_PKEY_free(pa);
    EVP_PKEY_free(pb);
    EVP_PKEY_free(alice);
    EVP_PKEY_free(bob);
    return h;
}

void bench_sessions(void) {
    uint8_t data[256];
    for (size_t i = 0; i < sizeof data; ++i) data[i] = 17 + i*43;
    uint64_t start;
    start = now_ns();
    measure("ed25519-boundary", 2, start, signatures(data, 0), 0x2144ca55e5087f5c);
    start = now_ns();
    measure("ed25519-altered", 2, start, signatures(data, 1), 0x18c430b5f877c8d8);
    start = now_ns();
    measure("x25519-agreement", 4, start, agreement(data), 0x65120a285d7ff1d5);
    start = now_ns();
    measure("noise-kk", 2, start, session(data, 0), 0x39eceff258b78bed);
    start = now_ns();
    measure("noise-altered-reply", 2, start, session(data, 1), 0xd2c181335464c095);
    start = now_ns();
    measure("noise-altered-record", 2, start, session(data, 2), 0xc28f71f70f7f65cd);
}
