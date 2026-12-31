#include "totals.h"
#include <stdbool.h>
#include <stddef.h>

uint64_t c_stats(const uint8_t *src, size_t n, struct Totals *dst,
                 uint64_t seed, uint64_t (*mix)(uint64_t)) {
    uint64_t total = seed;
    for (size_t i = 0; i < n; ++i) total += mix(src[i]);
    dst->total = total;
    dst->count = n;
    return total;
}

uint64_t c_transform(const uint8_t *src, size_t len, uint8_t *dst, size_t cap,
                     uint64_t salt, uint64_t bias) {
    size_t n = len < cap ? len : cap;
    for (size_t i = 0; i < n; ++i) dst[i] = (uint8_t)((src[i] ^ salt) + bias);
    return n;
}

int8_t c_signed(int8_t a, int16_t b, int32_t c, int64_t d, bool e, uint64_t f) {
    return e && b == -513 && c == -65537 && d == INT64_MIN && f == UINT64_MAX ? a : 0;
}
