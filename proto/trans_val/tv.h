#ifndef BLADE_TRANS_VAL_H
#define BLADE_TRANS_VAL_H
#include <stddef.h>
#include <stdint.h>

/* Verified MIR subset: 64-bit words, v0..v3 are the four SysV arguments.
 * All arithmetic wraps. Branch targets are instruction indices. LOOP marks
 * the single supported induction point, imm is its live-in register mask.
 * The verifier supplies valid memory accesses disjoint from private frames
 * and code, sufficient stack, and ABI-respecting callees with the given
 * addresses, four inputs, one result and no access to private state. */
enum { TV_REGS = 16 };
enum TvKind {
    TV_IMM, TV_ADD, TV_SUB, TV_MUL, TV_AND, TV_OR, TV_XOR,
    TV_SHL, TV_SHR,                    /* dst = a shift (imm & 63) */
    TV_LOAD, TV_STORE,                 /* dst = *a, *a = b */
    TV_CALL,                           /* dst = imm(a,b,c,d) */
    TV_BEQ, TV_BNE, TV_BLT, TV_BGE,    /* a vs b (unsigned), goto imm */
    TV_BNEG, TV_JMP, TV_LOOP, TV_RET   /* sign(a), goto imm, cut, ret a */
};
typedef struct {
    enum TvKind op;
    uint8_t dst, a, b, c, d;
    uint64_t imm;
} TvOp;

typedef struct { const TvOp *ops; size_t count; } TvMir;
typedef struct { const uint8_t *bytes; size_t count; uint64_t base; } TvCode;
typedef struct { size_t size; uint8_t bytes[1024]; } TvCert;

/* NULL means success. A certificate is just bytes[0..size); replay needs
 * the original MIR and code. No symbol, relocation or CFG data is trusted. */
const char *tv_prove(TvMir mir, TvCode code, TvCert *out);
const char *tv_check(TvMir mir, TvCode code, const TvCert *in);
#endif
