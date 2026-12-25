#include "loop.h"

static uint32_t saxpy(void *Q dst, const void *Q src, size_t n, float a) {
    float *y = dst;
    const float *x = src;
    for (size_t i = 0; i < n; ++i) y[i] += a * x[i];
    return 0;
}

static uint32_t sum(void *Q dst, const void *Q src, size_t n, float a) {
    (void)dst; (void)a;
    const uint32_t *x = src;
    uint32_t s = 0;
    for (size_t i = 0; i < n; ++i) s += x[i];
    return s;
}

static uint32_t copy(void *Q dst, const void *Q src, size_t n, float a) {
    (void)a;
    uint32_t *y = dst;
    const uint32_t *x = src;
    for (size_t i = 0; i < n; ++i) y[i] = x[i];
    return 0;
}

static uint32_t clamp(void *Q dst, const void *Q src, size_t n, float a) {
    (void)a;
    uint8_t *y = dst;
    const uint8_t *x = src;
    for (size_t i = 0; i < n; ++i)
        y[i] = x[i] < 17 ? 17 : (x[i] > 209 ? 209 : x[i]);
    return 0;
}

static uint32_t row_dot(void *Q vector, const void *Q row, size_t n, float a) {
    (void)a;
    const int16_t *x = row, *y = vector;
    uint32_t s = 0;
    for (size_t i = 0; i < n; ++i) s += (uint32_t)(x[i] * y[i]);
    return s;
}

const KernelFn TABLE[KERNELS] = {saxpy, sum, copy, clamp, row_dot};
