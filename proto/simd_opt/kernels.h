#ifndef BLADE_SIMD_OPT_H
#define BLADE_SIMD_OPT_H

#include <stddef.h>
#include <stdint.h>

typedef size_t scan_fn(const uint8_t *, size_t, uint8_t);
typedef void copy_fn(uint8_t *restrict, const uint8_t *restrict, size_t);
typedef void fill_fn(uint8_t *, size_t, uint8_t);
typedef float dot_fn(const float *, const float *, size_t);
typedef void block_fn(uint32_t *, size_t);

#define DECLARE(isa)                     \
    scan_fn blade_scan_##isa;            \
    copy_fn blade_copy_##isa;            \
    fill_fn blade_fill_##isa;            \
    dot_fn blade_dot_##isa;              \
    block_fn blade_chacha20_##isa
DECLARE(sse2);
DECLARE(avx2);

scan_fn gcc_scan;
copy_fn gcc_copy;
fill_fn gcc_fill;
dot_fn gcc_dot_split, gcc_dot_fused;
block_fn gcc_chacha20;

typedef struct {
    const char *name;
    scan_fn *scan;
    copy_fn *copy;
    fill_fn *fill;
    dot_fn *dot, *reference_dot;
    block_fn *block;
} Backend;

#define BACKEND(isa, mode) {#isa, blade_scan_##isa, blade_copy_##isa, blade_fill_##isa, \
                            blade_dot_##isa, gcc_dot_##mode, blade_chacha20_##isa}
static const Backend backends[] = {BACKEND(sse2, split), BACKEND(avx2, fused)};

#endif
