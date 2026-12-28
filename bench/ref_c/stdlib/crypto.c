/* Functional references for the fixed workload shapes in crypto.blade.
   These are not constant-time implementations or general-purpose APIs. */
#include "reference.h"
#include "../sha256.c"

void sha256_bytes(const uint8_t *s, size_t n, uint8_t out[32]) {
    uint32_t words[8];
    sha256(words, s, n);
    for (unsigned i = 0; i < 32; ++i) out[i] = words[i/4] >> (24 - (i%4)*8);
}

static uint32_t word(const uint8_t *p) {
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

static void put(uint8_t *p, uint32_t v) {
    for (int i = 0; i < 4; ++i) p[i] = v >> (8*i);
}

/* BLAKE2s and ChaCha20 share the column and diagonal index schedule. */
static const uint8_t lanes[8][4] = {
    {0,4,8,12}, {1,5,9,13}, {2,6,10,14}, {3,7,11,15},
    {0,5,10,15}, {1,6,11,12}, {2,7,8,13}, {3,4,9,14}
};

void blake2s(const uint8_t key[32], const uint8_t *s, size_t n, uint8_t out[32]) {
    static const uint32_t iv[] = {
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
    };
    static const uint8_t order[10][16] = {
        {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15},
        {14,10,4,8,9,15,13,6,1,12,0,2,11,7,5,3},
        {11,8,12,0,5,2,15,13,10,14,3,6,7,1,9,4},
        {7,9,3,1,13,12,11,14,2,6,5,10,4,0,15,8},
        {9,0,5,7,2,4,10,15,14,1,11,12,6,8,3,13},
        {2,12,6,10,0,11,8,3,4,13,7,5,15,14,1,9},
        {12,5,1,15,14,13,4,10,0,7,6,3,9,2,8,11},
        {13,11,7,14,12,1,3,9,5,0,15,4,8,6,2,10},
        {6,15,14,9,11,3,0,8,12,2,13,7,1,4,10,5},
        {10,2,8,4,7,6,1,5,15,11,9,14,3,12,13,0}
    };
    uint32_t h[8], m[16] = {0};
    memcpy(h, iv, sizeof h);
    h[0] ^= 0x01012020; /* fanout 1, depth 1, 32-byte key and digest */
    for (int i = 0; i < 8; ++i) m[i] = word(key + 4*i);
    check(n % 64 == 0, "blake2s: whole blocks only");
    for (size_t pos = 0;; pos += 64) {
        if (pos) for (int i = 0; i < 16; ++i) m[i] = word(s + (pos - 64) + 4*i);
        uint32_t v[16];
        memcpy(v, h, sizeof h);
        memcpy(v + 8, iv, sizeof iv);
        uint64_t count = pos + 64;
        v[12] ^= (uint32_t)count;
        v[13] ^= count >> 32;
        if (pos == n) v[14] = ~v[14];
        for (int r = 0; r < 10; ++r) {
            for (int i = 0; i < 8; ++i) {
                const uint8_t *p = lanes[i];
                uint32_t a = v[p[0]], b = v[p[1]], c = v[p[2]], d = v[p[3]];
                a += b + m[order[r][2*i]];
                d = ror(d ^ a, 16);
                c += d;
                b = ror(b ^ c, 12);
                a += b + m[order[r][2*i + 1]];
                d = ror(d ^ a, 8);
                c += d;
                b = ror(b ^ c, 7);
                v[p[0]] = a; v[p[1]] = b; v[p[2]] = c; v[p[3]] = d;
            }
        }
        for (int i = 0; i < 8; ++i) h[i] ^= v[i] ^ v[i+8];
        if (pos == n) break;
    }
    for (int i = 0; i < 8; ++i) put(out + 4*i, h[i]);
}

static void block(const uint8_t *key, const uint8_t *nonce, uint32_t counter, uint8_t out[64]) {
    uint32_t v[16], initial[16] = {0x61707865, 0x3320646e, 0x79622d32, 0x6b206574};
    for (int i = 0; i < 8; ++i) initial[i+4] = word(key + 4*i);
    initial[12] = counter;
    for (int i = 0; i < 3; ++i) initial[i+13] = word(nonce + 4*i);
    memcpy(v, initial, sizeof v);
    for (int r = 0; r < 10; ++r) {
        for (int i = 0; i < 8; ++i) {
            const uint8_t *p = lanes[i];
            uint32_t a = v[p[0]], b = v[p[1]], c = v[p[2]], d = v[p[3]];
            a += b; d = ror(d ^ a, 16);
            c += d; b = ror(b ^ c, 20);
            a += b; d = ror(d ^ a, 24);
            c += d; b = ror(b ^ c, 25);
            v[p[0]] = a; v[p[1]] = b; v[p[2]] = c; v[p[3]] = d;
        }
    }
    for (int i = 0; i < 16; ++i) put(out + 4*i, initial[i] + v[i]);
}

void chacha20(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *s,
              size_t n, uint8_t *out) {
    check(n % 64 == 0, "chacha20: whole blocks only");
    for (size_t i = 0; i < n; i += 64) {
        uint8_t stream[64];
        block(key, nonce, 1 + i / 64, stream);
        for (int j = 0; j < 64; ++j) out[i+j] = s[i+j] ^ stream[j];
    }
}

enum { mask = 0x3ffffff };

static void carry(uint64_t h[5]) {
    for (int i = 0; i < 4; ++i) {
        h[i+1] += h[i] >> 26;
        h[i] &= mask;
    }
    h[0] += 5 * (h[4] >> 26);
    h[4] &= mask;
}

/* Poly1305 on full padded blocks. In radix 2^26, limb five wraps to 5. */
static void absorb(uint64_t h[5], const uint64_t r[5], const uint8_t *p) {
    uint64_t a[5];
    for (int i = 0; i < 5; ++i) a[i] = h[i] + ((word(p + 3*i) >> (2*i)) & mask);
    a[4] += 1 << 24;
    for (int i = 0; i < 5; ++i) {
        uint64_t sum = 0;
        for (int j = 0; j <= i; ++j) sum += a[j] * r[i-j];
        for (int j = i + 1; j < 5; ++j) sum += 5 * a[j] * r[5+i-j];
        h[i] = sum;
    }
    carry(h);
    h[1] += h[0] >> 26;
    h[0] &= mask;
}

void seal(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *s,
          size_t n, uint8_t *out, uint8_t tag[16]) {
    uint8_t one[64], aad[16] = "test", lengths[16] = {4};
    chacha20(key, nonce, s, n, out);
    block(key, nonce, 0, one);
    const uint64_t r[5] = {
        word(one) & mask, (word(one+3) >> 2) & 0x3ffff03,
        (word(one+6) >> 4) & 0x3ffc0ff, (word(one+9) >> 6) & 0x3f03fff,
        (word(one+12) >> 8) & 0xfffff
    };
    uint64_t h[5] = {0};
    absorb(h, r, aad);
    for (size_t i = 0; i < n; i += 16) absorb(h, r, out + i);
    for (int i = 0; i < 8; ++i) lengths[8+i] = (uint64_t)n >> (8*i);
    absorb(h, r, lengths);
    carry(h);
    carry(h);
    uint64_t reduced[5], c = 5;
    for (int i = 0; i < 5; ++i) {
        c += h[i];
        reduced[i] = c & mask;
        c >>= 26;
    }
    if (c) memcpy(h, reduced, sizeof h);
    c = 0;
    for (int i = 0; i < 4; ++i) {
        uint32_t part = (h[i] >> (6*i)) | (h[i+1] << (26 - 6*i));
        c += (uint64_t)part + word(one + 16 + 4*i);
        put(tag + 4*i, c);
        c >>= 32;
    }
}
