#include "kernels.h"

size_t gcc_scan(const uint8_t *a, size_t n, uint8_t key) {
    for (size_t i = 0; i < n; ++i)
        if (a[i] == key) return i;
    return n;
}

void gcc_copy(uint8_t *restrict dst, const uint8_t *restrict src, size_t n) {
    for (size_t i = 0; i < n; ++i) dst[i] = src[i];
}

void gcc_fill(uint8_t *a, size_t n, uint8_t key) {
    for (size_t i = 0; i < n; ++i) a[i] = key;
}

// This is the numerical contract, including association and tail order.
// Only the fused contract permits a single rounding per multiply-add.
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
static inline float dot(const float *x, const float *y, size_t n, int fused) {
    float acc[32] = {0};
    size_t i = 0;
    for (; n - i >= 32; i += 32) {
        for (size_t j = 0; j < 32; ++j) {
            float a = x[i + j], b = y[i + j];
            acc[j] = fused ? __builtin_fmaf(a, b, acc[j]) : acc[j] + a * b;
        }
    }
    for (size_t step = 16; step; step /= 2)
        for (size_t j = 0; j < step; ++j) acc[j] += acc[j + step];
    float sum = acc[0];
    for (; i < n; ++i)
        sum = fused ? __builtin_fmaf(x[i], y[i], sum) : sum + x[i] * y[i];
    return sum;
}

float gcc_dot_split(const float *x, const float *y, size_t n) {
    return dot(x, y, n, 0);
}

float gcc_dot_fused(const float *x, const float *y, size_t n) {
    return dot(x, y, n, 1);
}
#pragma GCC pop_options

static inline uint32_t rotl(uint32_t x, unsigned n) {
    return (x << n) | (x >> (32 - n));
}

#define QR(a, b, c, d) do {                          \
    w[a] += w[b]; w[d] = rotl(w[d] ^ w[a], 16);    \
    w[c] += w[d]; w[b] = rotl(w[b] ^ w[c], 12);    \
    w[a] += w[b]; w[d] = rotl(w[d] ^ w[a], 8);     \
    w[c] += w[d]; w[b] = rotl(w[b] ^ w[c], 7);     \
} while (0)

// Each 16-word state is an independent RFC 8439 block input.
void gcc_chacha20(uint32_t *state, size_t blocks) {
    for (size_t b = 0; b < blocks; ++b, state += 16) {
        uint32_t w[16];
        for (size_t i = 0; i < 16; ++i) w[i] = state[i];
        for (unsigned i = 0; i < 10; ++i) {
            QR(0, 4, 8, 12); QR(1, 5, 9, 13); QR(2, 6, 10, 14); QR(3, 7, 11, 15);
            QR(0, 5, 10, 15); QR(1, 6, 11, 12); QR(2, 7, 8, 13); QR(3, 4, 9, 14);
        }
        for (size_t i = 0; i < 16; ++i) state[i] += w[i];
    }
}
