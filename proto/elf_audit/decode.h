#ifndef BLADE_MACHINE_DECODE_H
#define BLADE_MACHINE_DECODE_H
#include "verify.h"

enum Op { BAD, NOP, MOV, LEA, ZX, ADD, OR, AND, SUB, XOR, CMP, TEST, MUL, DIV,
          SIGN, INC, DEC, PUSH, POP, LEAVE, CALL, JMP, JCC, SET, CMOV, RET, SYSCALL };
enum { MEMORY = -1, IMMEDIATE = -2, NO_REG = -3, RIP = -4 };
typedef struct {
    int r, base, index, scale;
    uint64_t val;
} Arg;
typedef struct { enum Op op; Arg d, s; int width, cc; unsigned len; } Ins;
typedef struct { const unsigned char *bytes; unsigned left, n; int rex; } Cursor;

static inline uint64_t le(const unsigned char *p, unsigned n) {
    uint64_t value = 0;
    for (unsigned i = 0; i < n; i++) value |= (uint64_t)p[i] << (i * 8);
    return value;
}
static inline uint64_t take(Cursor *c, unsigned n) {
    if (c->n > c->left || n > c->left - c->n) { c->n = 16; return 0; }
    c->n += n;
    return le(c->bytes + c->n - n, n);
}
static inline uint64_t disp(Cursor *c, unsigned n) {
    uint64_t v = take(c, n);
    uint64_t top = UINT64_C(1) << (8 * n - 1);
    return (v ^ top) - top;
}
static inline Arg reg(int n) { return (Arg){.r = n}; }
static inline Arg imm(uint64_t v) { return (Arg){.r = IMMEDIATE, .val = v}; }
static inline Arg modrm(Cursor *c, int *field) {
    int m = take(c, 1), mod = m >> 6, b = m & 7, ext = (c->rex & 1) * 8;
    *field = ((m >> 3) & 7) + (c->rex & 4) * 2;
    if (mod == 3) return reg(b + ext);
    Arg a = {.r = MEMORY, .index = NO_REG};
    if (b == SP) {
        int sib = take(c, 1);
        a.scale = 1 << (sib >> 6);
        a.index = ((sib >> 3) & 7) + (c->rex & 2) * 4;
        if (a.index == SP) a.index = NO_REG;
        b = sib & 7;
        a.base = !mod && b == BP ? NO_REG : b + ext;
    } else a.base = !mod && b == BP ? RIP : b + ext;
    if (mod == 1) a.val = disp(c, 1);
    else if (mod == 2 || (!mod && b == BP)) a.val = disp(c, 4);
    return a;
}
static inline int high_byte(int r, int rex) {
    return !rex && r >= SP && r <= DI;
}
/* Fail closed on prefixes, widths and opcodes outside the compiler subset.
   Direct control transfers use end-relative immediates, never decoded text. */
static inline Ins decode(const unsigned char *p, size_t left) {
    Cursor c = {p, left > 15 ? 15 : (unsigned)left, 0, 0};
    int b = take(&c, 1), field;
    if ((b & 0xf0) == 0x40) { c.rex = b; b = take(&c, 1); }
    int ext = (c.rex & 1) * 8;
    Ins i = {.width = (c.rex & 8) ? 8 : 4};
    static const enum Op alu[8] = { ADD, OR, BAD, BAD, AND, SUB, XOR, CMP };
    if (b == 0x90 && !ext) i.op = NOP;
    else if (b == 0xc3) i.op = RET;
    else if (b == 0xc9) i.op = LEAVE;
    else if (b == 0x99) i.op = SIGN;
    else if ((b & 0xf0) == 0x50) {
        i.op = b < 0x58 ? PUSH : POP; i.d = reg((b & 7) + ext);
    } else if (b == 0x68 || b == 0x6a) {
        i.op = PUSH; i.d = imm(disp(&c, b == 0x68 ? 4 : 1));
    } else if ((b & 0xf8) == 0xb8) {
        i.op = MOV; i.d = reg((b & 7) + ext); i.s = imm(take(&c, i.width));
    } else if ((b & 0xf0) == 0x70 || b == 0xe8 || b == 0xe9 || b == 0xeb) {
        i.op = b == 0xe8 ? CALL : b < 0x80 ? JCC : JMP; i.cc = b & 15;
        i.d = imm(disp(&c, b < 0x80 || b == 0xeb ? 1 : 4));
    } else if (b == 0x0f) {
        b = take(&c, 1); i.cc = b & 15;
        if (b == 5) i.op = SYSCALL;
        else if ((b >> 4) == 8) { i.op = JCC; i.d = imm(disp(&c, 4)); }
        else {
            i.s = modrm(&c, &field); i.d = reg(field);
            if (b == 0x1f && !(field & 7)) i.op = NOP;
            else if ((b >> 4) == 4) i.op = CMOV;
            else if ((b >> 4) == 9 && !high_byte(i.s.r, c.rex)) { i.op = SET; i.d = i.s; }
            else if (b == 0xb6 && !high_byte(i.s.r, c.rex)) i.op = ZX;
            else if (b == 0xaf) i.op = MUL;
        }
    } else if (b < 0x40 && (b & 7) == 5) {
        i.op = alu[b >> 3]; i.d = reg(AX); i.s = imm(disp(&c, 4));
    } else if (b == 0x85 || b == 0x89 || b == 0x8b || b == 0x8d ||
               (b < 0x40 && ((b & 7) == 1 || (b & 7) == 3))) {
        Arg m = modrm(&c, &field);
        int reverse = (b & 2) || b == 0x8d;
        i.d = reverse ? reg(field) : m; i.s = reverse ? m : reg(field);
        if (b == 0x8d) i.op = m.r == MEMORY ? LEA : BAD;
        else if (b == 0x85) i.op = TEST;
        else i.op = b < 0x40 ? alu[b >> 3] : MOV;
    } else if (b == 0x81 || b == 0x83 || b == 0xc7 || b == 0xf7 || b == 0xff) {
        i.d = modrm(&c, &field); field &= 7;
        if (b == 0xff) {
            static const enum Op group[] = { INC, DEC, CALL, BAD, JMP, BAD, PUSH, BAD };
            i.op = group[field];
        } else if (b == 0xf7 && field >= 6) i.op = DIV;
        else if (b == 0x81 || b == 0x83 || field == 0) {
            i.op = b == 0xc7 ? MOV : b == 0xf7 ? TEST : alu[field];
            i.s = imm(disp(&c, b == 0x83 ? 1 : 4));
        }
    }
    if (c.n > c.left) i.op = BAD;
    i.len = c.n;
    return i;
}
#endif
