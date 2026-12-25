#include "bench.h"

enum { count = 100000000, lanes = 32 };
_Static_assert(count % lanes == 0, "whole SIMD batches");
const struct workload workload = {count, "pairs", UINT64_C(0xc54602aa)};
_Alignas(64) static float a[count], b[count];
static float result;

void prepare(void) {
    /* Binary fractions with exactly representable products, even with FMA. */
    uint64_t seed = 3;
    for (size_t i = 0; i < count; ++i) {
        uint64_t r = random64(&seed);
        a[i] = ((int)(r & 255) - 128) / 64.0f;
        b[i] = ((int)((r >> 32) & 255) - 128) / 64.0f;
    }
}

void run(void) {
    /* Fixed reduction order exposes SIMD without requiring -ffast-math. */
    float sums[lanes] = {0};
    for (size_t i = 0; i < count; i += lanes) {
        for (size_t j = 0; j < lanes; ++j) sums[j] += a[i + j] * b[i + j];
    }
    result = 0;
    for (size_t j = 0; j < lanes; ++j) result += sums[j];
}

uint64_t checksum(void) {
    uint32_t bits;
    memcpy(&bits, &result, sizeof bits);
    return bits;
}
