#ifndef BLADE_TRANS_VAL_V2_H
#define BLADE_TRANS_VAL_V2_H
#include <stddef.h>
#include <stdint.h>

/* Defined MIR runs own their accessed bytes, never code, private frames
 * or return addresses. Calls target separately validated SysV functions
 * with four inputs, one result and no access to caller-private storage.
 * v0..v3 are the arguments. Words wrap, narrow operations zero-extend. */
enum { TV_REGS = 24, TV_SLOTS = 32 };
enum TvKind {
    TV_IMM, TV_ADD, TV_SUB, TV_MUL, TV_AND, TV_OR, TV_XOR, TV_SHL, TV_SHR,
    TV_ADD32, TV_AND32, TV_XOR32, TV_NOT32, TV_ROR32,
    TV_LOAD, TV_STORE, TV_LOAD8, TV_STORE8, TV_LOAD32, TV_STORE32,
    TV_CALL,                     /* dst = imm(a,b,c,d) */
    TV_BEQ, TV_BNE, TV_BLT, TV_BGE, TV_BNEG, TV_JMP, TV_RET,
    TV_LOOP,                     /* induction point, direct live-in mask in imm */
    TV_LINK                      /* immediately after LOOP: a + (int8)c*b + imm */
};
typedef struct {
    enum TvKind op;
    uint8_t dst, a, b, c, d;
    uint64_t imm;
} TvOp;

typedef struct { const TvOp *ops; size_t count; } TvMir;
typedef struct { const uint8_t *bytes; size_t count; uint64_t base; } TvCode;
typedef struct { size_t size; uint8_t bytes[4096]; } TvCert;

/* Validate the physical separation premise at an ABI boundary. Stack is
 * the budget below entry rsp for this activation, including any outgoing
 * return address. A callee must establish its own contract on entry. */
typedef struct { uint64_t base, size; int writable; } TvSlice;
typedef struct {
    uint64_t rsp, stack;
    const TvSlice *caps;
    size_t count;
} TvEntry;
int tv_separate(uint64_t rsp, uint64_t stack, const TvSlice *caps, size_t n);
const char *tv_check_entry(TvMir, TvCode, const TvCert *, TvEntry);

/* NULL means success. Replay needs the original MIR and raw relocated code. */
const char *tv_prove(TvMir mir, TvCode code, TvCert *out);
const char *tv_check(TvMir mir, TvCode code, const TvCert *in);
#endif
