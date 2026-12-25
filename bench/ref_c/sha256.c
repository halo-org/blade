#include "bench.h"

enum { size = 64 * 1024 * 1024 };
const struct workload workload = {size, "bytes", UINT64_C(0x281e519df3077b55)};
static uint8_t input[size];
static uint32_t digest[8];

void prepare(void) {
    for (size_t i = 0; i < size; ++i) input[i] = (uint8_t)i;
}

static uint32_t ror(uint32_t x, unsigned n) {
    return (x >> n) | (x << (32 - n));
}

static void compress(uint32_t state[8], const uint8_t block[64]) {
    static const uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5,
        0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
        0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
        0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
        0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
        0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
        0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5,
        0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
        0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
    };
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
        const uint8_t *p = block + 4 * i;
        w[i] = ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
    }
    for (int i = 16; i < 64; ++i) {
        uint32_t x = w[i - 15], y = w[i - 2];
        uint32_t s0 = ror(x, 7) ^ ror(x, 18) ^ (x >> 3);
        uint32_t s1 = ror(y, 17) ^ ror(y, 19) ^ (y >> 10);
        w[i] = s1 + w[i - 7] + s0 + w[i - 16];
    }
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
    for (int i = 0; i < 64; ++i) {
        uint32_t s1 = ror(e, 6) ^ ror(e, 11) ^ ror(e, 25);
        uint32_t s0 = ror(a, 2) ^ ror(a, 13) ^ ror(a, 22);
        uint32_t t1 = h + s1 + ((e & f) ^ (~e & g)) + k[i] + w[i];
        uint32_t t2 = s0 + ((a & b) ^ (a & c) ^ (b & c));
        h = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }
    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
    state[5] += f;
    state[6] += g;
    state[7] += h;
}

static void sha256(uint32_t out[8], const uint8_t *p, size_t n) {
    const uint32_t initial[] = {
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
    };
    memcpy(out, initial, sizeof initial);
    uint64_t bits = (uint64_t)n * 8;
    while (n >= 64) {
        compress(out, p);
        n -= 64;
        p += 64;
    }
    uint8_t tail[128] = {0};
    size_t padded = n >= 56 ? 128 : 64;
    memcpy(tail, p, n);
    tail[n] = 0x80;
    for (size_t i = 0; i < 8; ++i) tail[padded - 1 - i] = bits >> (i * 8);
    compress(out, tail);
    if (padded == 128) compress(out, tail + 64);
}

void run(void) {
    sha256(digest, input, size);
}

uint64_t checksum(void) {
    /* Cross-checked against sha256sum for 00..ff repeated 262144 times. */
    static const uint32_t expected[] = {
        0x281e519d, 0xf3077b55, 0x7c6b03f5, 0xda83c4e8,
        0xd3972192, 0x59615dd7, 0xc3308f89, 0xcae8f2a6
    };
    check(!memcmp(digest, expected, sizeof digest), "SHA-256 mismatch");
    return ((uint64_t)digest[0] << 32) | digest[1];
}
