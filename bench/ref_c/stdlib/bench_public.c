/* Fixed public benchmark inputs from pk_crypto.blade. Use the installed
   libcrypto provider for interoperability, not a second arithmetic stack. */
#define _POSIX_C_SOURCE 200809L
#include "reference.h"
#include "../timer.h"
#include <openssl/evp.h>

#if !defined(EVP_PKEY_ED25519) || !defined(EVP_PKEY_X25519)
#error "The stdlib references require OpenSSL with Ed25519 and X25519 support"
#endif

static uint64_t digest(uint64_t hash, const uint8_t *data, size_t n) {
    for (size_t i = 0; i < n; ++i) hash = fold(hash, data[i]);
    return hash;
}

static void derive(const uint8_t scalar[32], EVP_PKEY *peer, uint8_t out[32]) {
    EVP_PKEY *key = EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, NULL, scalar, 32);
    check(key != NULL, "X25519 scalar import");
    EVP_PKEY_CTX *ctx = EVP_PKEY_CTX_new(key, NULL);
    size_t n = 32;
    check(ctx && EVP_PKEY_derive_init(ctx) == 1 && EVP_PKEY_derive_set_peer(ctx, peer) == 1 &&
          EVP_PKEY_derive(ctx, out, &n) == 1 && n == 32, "X25519 derive");
    EVP_PKEY_CTX_free(ctx);
    EVP_PKEY_free(key);
}

void bench_public(void) {
    uint8_t data[16384], out[64], seed[32], scalar[32], point[32], signatures[4][64];
    for (size_t i = 0; i < sizeof data; ++i) data[i] = i*37 + 11;
    for (unsigned i = 0; i < 32; ++i) {
        seed[i] = scalar[i] = i;
        point[i] = i + 1;
    }
    /* Load the provider before starting the first interval. */
    unsigned size;
    check(EVP_Digest(data, sizeof data, out, &size, EVP_sha512(), NULL) == 1 && size == 64,
          "SHA-512 provider");
    uint64_t hash = 0, start = now_ns();
    for (unsigned i = 0; i < 128; ++i) {
        data[0] = i;
        check(EVP_Digest(data, sizeof data, out, &size, EVP_sha512(), NULL) == 1 && size == 64,
              "SHA-512");
        hash = digest(hash, out, size);
    }
    measure("sha512-16KiB", 128, start, hash, 0x4271d41cfae44ffc);

    EVP_PKEY *peer = EVP_PKEY_new_raw_public_key(EVP_PKEY_X25519, NULL, point, sizeof point);
    check(peer != NULL, "X25519 point import");
    hash = 0;
    start = now_ns();
    for (unsigned i = 0; i < 16; ++i) {
        scalar[5] = i;
        derive(scalar, peer, out);
        hash = digest(hash, out, 32);
    }
    measure("x25519", 16, start, hash, 0x6872d528968d813e);
    EVP_PKEY_free(peer);

    EVP_PKEY *key = EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, NULL, seed, sizeof seed);
    size_t len = 32;
    check(key && EVP_PKEY_get_raw_public_key(key, out, &len) == 1 && len == 32, "Ed25519 public key");
    EVP_PKEY *pub = EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, NULL, out, len);
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    check(pub && ctx, "Ed25519 setup");
    hash = 0;
    start = now_ns();
    for (unsigned i = 0; i < 4; ++i) {
        data[0] = i;
        len = sizeof signatures[i];
        check(EVP_DigestSignInit(ctx, NULL, NULL, NULL, key) == 1 &&
              EVP_DigestSign(ctx, signatures[i], &len, data, 128) == 1 && len == 64, "Ed25519 sign");
        hash = digest(hash, signatures[i], len);
    }
    measure("ed25519-sign", 4, start, hash, 0xb4a7367cadfb14c3);
    hash = 0;
    start = now_ns();
    for (unsigned i = 0; i < 4; ++i) {
        data[0] = i;
        check(EVP_DigestVerifyInit(ctx, NULL, NULL, NULL, pub) == 1, "Ed25519 verifier");
        int valid = EVP_DigestVerify(ctx, signatures[i], sizeof signatures[i], data, 128);
        check(valid == 1, "Ed25519 verify");
        hash = fold(hash, valid);
    }
    measure("ed25519-verify", 4, start, hash, 0x9754960851509f5c);
    EVP_MD_CTX_free(ctx);
    EVP_PKEY_free(pub);
    EVP_PKEY_free(key);
}
