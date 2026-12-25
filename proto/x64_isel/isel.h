#ifndef BLADE_ISEL_H
#define BLADE_ISEL_H

#include "x64.h"

/* Post-allocation CFG-SSA. Values are 64-bit words, including addresses.
 * Row IDs start at 1. Instructions of a block are consecutive; the last
 * must be a terminator. PHIs have two coalesced inputs (entry/back edge).
 * Input values occupy their assigned GPR until last use. Reserve r10/r11
 * throughout and rax/rdx across divides. Memory accesses require valid
 * effective addresses. The instruction selector is not an MIR verifier. */
enum { MAX_ROWS = 128, MAX_BLOCKS = 16 };
typedef enum {
    ARG, PHI, LIT, COPY, Z32, ADD, XOR, MULI, ADDI, SHRI, ADDR, LOAD,
    UDIV, UMOD, SDIV, SMOD, SEL, BOOL, CARRY, MASK, POP, CLZ, CTZ, CRC,
    BR, NZ, JUMP, RETURN
} Op;

typedef struct {
    Op op;
    uint8_t reg, a, b, c, d;
    uint8_t cc, scale, yes, no, likely;
    int64_t k;
} Row;

typedef struct {
    int n, nb;
    Row row[MAX_ROWS];
    struct { int start, end, loop; } block[MAX_BLOCKS];
} Mir;

typedef struct {
    unsigned moves, zero_ext, compares, tests, fallthrough, fused, leas;
    unsigned magic, cmov, setcc, adc, sbb, aligned, reductions;
} Stats;

/* Lower a complete function. Link its local branches before returning.
 * In baseline mode emit direct, unfused MIR operations in block order. */
int select_x64(XCode *code, const Mir *mir, int optimize, Stats *stats);

#endif
