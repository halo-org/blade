#ifndef BLADE_SIMD_H
#define BLADE_SIMD_H
#include <stddef.h>
#include <stdint.h>

/* SysV args: out, a, b, n, c, d. Inputs may alias each other, never
 * output. MAP owns n elements; fixed transforms own one vector per
 * input. QUARTER writes four vectors, DOT one f32, MASK returns u32.
 * FP observations are result bits, masked RN-even without DAZ/FTZ.
 * The caller supplies valid nonwrapping slices and CPU feature gates. */
typedef enum { MAP, MASK, DOT, QUARTER } Form;
typedef enum {
    ADD, SUB, XOR, AND, OR, EQ8, MIN8, MAX8, FADD, FMUL, FMA, ROL32, SUM4
} Op;
/* Registers 0..arity-1 start with the corresponding input. d op= s;
 * FMA is fused s*k+d, ROL32 rotates d by k. Result starts at v0. */
typedef struct { uint8_t op, d, s, k; } Inst;
typedef struct {
    uint8_t form, width, elem, arity, shift, count;
    Inst ops[16];
} Program;
typedef struct { size_t n; uint8_t bytes[1024]; } Code;
/* Little endian proof offsets delimit independently checked live-out
 * relations. A map has prologue, vector and tail witnesses. */
typedef struct { unsigned size; uint8_t bytes[6]; } Proof;
int emit(const Program *, Code *);
int prove(const Program *, const Code *, Proof *);
int check(const Program *, const Code *, const Proof *);
#endif
