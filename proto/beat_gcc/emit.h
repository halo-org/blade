#ifndef BEAT_GCC_EMIT_H
#define BEAT_GCC_EMIT_H
#include "elf64.h"

/* Private calling convention: DI = start, SI = end, DX = digest output.
 * All GPRs except SP are caller-clobbered. T24 owns encoding and fixups. */
enum { AX, CX, DX, BX, SP, BP, SI, DI, R8, R9, R10, R11, R12, R13, R14, R15 };
extern XCode code;
XLabel *label(void);
void emit_sort(unsigned cutoff, unsigned block);
void emit_sha(int portable);

static inline void bind(XLabel *l) { x_bind(&code, l); }
static inline void jump(int cc, XLabel *l) { x_branch(&code, cc, l, 0); }
static inline void near(int cc, XLabel *l) { x_branch(&code, cc, l, 1); }
static inline void imm(int reg, int value) { x_imm(&code, X_MOV, 32, xr(reg), value); }
static inline void alu(int op, int dst, int src) { x_alu(&code, op, 64, dst, xr(src), 0); }
static inline void add(int reg, int n) { x_imm(&code, X_ADD, 64, xr(reg), n); }
static inline void mov(int dst, int src) { alu(X_MOV, dst, src); }
static inline void load(int reg, XRM m) { x_alu(&code, X_MOV, 64, reg, m, 0); }
static inline void store(XRM m, int reg) { x_alu(&code, X_MOV, 64, reg, m, 1); }
static inline void lea(int reg, XRM m) { x_lea(&code, 64, reg, m); }
static inline void cmp(int lhs, int rhs) { alu(X_CMP, lhs, rhs); }
static inline void cmov(int cc, int dst, int src) { x_cmov(&code, cc, 64, dst, xr(src)); }
static inline void clear(int reg) { x_alu(&code, X_XOR, 32, reg, xr(reg), 0); }
static inline void ret(void) { x_simple(&code, X_RET); }
#endif
