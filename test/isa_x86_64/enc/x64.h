#ifndef BLADE_X64_H
#define BLADE_X64_H

#include <stdint.h>

/* Specialize ModRM/SIB and immediate paths for constant operand forms.
   With EVEX forms, both GCC and Clang can leave the generic encoder
   in the hot loop even at -O3. */
#if defined(__GNUC__) && defined(__OPTIMIZE__) && !defined(__OPTIMIZE_SIZE__)
#define X_ENCODE static inline __attribute__((always_inline))
#else
#define X_ENCODE static inline
#endif

/* Caller owns all storage. Zero-initialize labels and keep them alive until
   x_link. Code offsets (including any file header) are in bytes. */
typedef struct { uint32_t pos; int bound; } XLabel;
typedef struct {
    const XLabel *target;
    int32_t add;
    uint32_t pos;
    uint8_t width, tail;
} XFix;
typedef struct {
    uint8_t *data;
    uint32_t cap, n;
    XFix *fix;
    uint32_t maxfix, nfix;
    enum { X_SUCCESS, X_FULL, X_BAD, X_RANGE, X_UNBOUND, X_DUP } error;
} XCode;

static inline XCode x_init(uint8_t *buf, uint32_t cap, XFix *fix, uint32_t count) {
    return (XCode){.data = buf, .cap = cap, .fix = fix, .maxfix = count,
                   .error = (!buf && cap) || (!fix && count) ? X_BAD : X_SUCCESS};
}
static inline void x_le(uint8_t *p, uint64_t v, unsigned n) {
    for (unsigned i = 0; i < n; ++i, v >>= 8) p[i] = (uint8_t)v;
}
X_ENCODE void x_put(XCode *c, uint64_t v, unsigned n) {
    if (c->error) return;
    if (n > c->cap - c->n) { c->error = X_FULL; return; }
    if (n) x_le(c->data + c->n, v, n);
    c->n += n;
}
static inline void x_bytes(XCode *c, const void *src, uint32_t n) {
    if (c->error) return;
    if (n > c->cap - c->n) { c->error = X_FULL; return; }
    for (uint32_t i = 0; i < n; i++) c->data[c->n++] = ((const uint8_t *)src)[i];
}
static inline void x_bind(XCode *c, XLabel *l) {
    if (c->error) return;
    if (!l || l->bound) { c->error = l ? X_DUP : X_BAD; return; }
    *l = (XLabel){c->n, 1};
}
static inline int x_i8(int64_t v) { return INT8_MIN <= v && v <= INT8_MAX; }
static inline int x_i32(int64_t v) { return INT32_MIN <= v && v <= INT32_MAX; }
static inline void x_patch(XCode *c, XFix f) {
    if (!f.target->bound) { c->error = X_UNBOUND; return; }
    int64_t v = (int64_t)f.target->pos + f.add - f.pos - f.width - f.tail;
    if (f.width == 1 ? !x_i8(v) : !x_i32(v)) c->error = X_RANGE;
    else x_le(c->data + f.pos, v, f.width);
}
/* RIP is the end of the entire instruction, including any trailing immediate. */
X_ENCODE void x_ref(XCode *c, const XLabel *l, int32_t add, int width, int tail) {
    if (c->error) return;
    if (!l) { c->error = X_BAD; return; }
    XFix f = {l, add, c->n, width, tail};
    x_put(c, 0, width);
    if (c->error) return;
    if (l->bound) x_patch(c, f);
    else if (c->nfix == c->maxfix) c->error = X_FULL;
    else c->fix[c->nfix++] = f;
}
static inline int x_link(XCode *c) {
    for (uint32_t i = 0; !c->error && i < c->nfix; ++i) x_patch(c, c->fix[i]);
    c->nfix = 0;
    return !c->error;
}

enum { X_RIP = -2, X_NONE, X_AX, X_CX, X_DX, X_BX, X_SP, X_BP, X_SI, X_DI,
       X_R8, X_R9, X_R10, X_R11, X_R12, X_R13, X_R14, X_R15, X_AH, X_CH, X_DH, X_BH };
typedef struct { int base, index, scale; int64_t disp; const XLabel *target; } XRM;
static inline XRM xr(int r) { return (XRM){r, X_NONE, 0, 0, 0}; }
static inline XRM xm(int b, int64_t d) { return (XRM){b, X_NONE, 1, d, 0}; }
static inline XRM xs(int b, int i, int scale, int64_t d) { return (XRM){b, i, scale ? scale : -1, d, 0}; }
static inline XRM xip(const XLabel *l, int64_t d) { return (XRM){X_RIP, X_NONE, 1, d, l}; }
static inline int x_bits(int w) { return w == 8 || w == 16 || w == 32 || w == 64; }
static inline int x_reg(int r, int w) { return (unsigned)r < (w == 8 ? 20u : 16u); }

/* Opcode descriptor: pp:map:opcode, with VEX pp and m-mmmm values. v=-1
   selects legacy prefixes. A zero register width denotes an opcode extension. */
X_ENCODE void x_encode(XCode *c, unsigned op, int rw, int r, int mw, XRM m,
                       int v, uint64_t imm, int bytes, int tuple, int mask) {
    int b = m.base, i = m.index, mem = m.scale != 0, w = rw ? rw : mw;
    if (c->error) return;
    if (!x_i32(m.disp)) { c->error = X_RANGE; return; }
    if (!x_reg(r, rw) || (!mem && !x_reg(b, mw)) ||
        (mem && (b < X_RIP || b > 15 || i < X_NONE || i > 15 || i == X_SP ||
                 (b == X_RIP && i != X_NONE) || (m.scale != 1 && m.scale != 2 &&
                  m.scale != 4 && m.scale != 8) || (i == X_NONE && m.scale != 1)))) {
        c->error = X_BAD; return;
    }
    int high = r >= X_AH || b >= X_AH;
    int bare = (rw == 8 && r >= 4 && r <= 7) || (!mem && mw == 8 && b >= 4 && b <= 7);
    if (r >= X_AH) r -= 12;
    if (b >= X_AH) b -= 12;
    unsigned rex = (w == 64) * 8 + (r >= 8) * 4 + (i >= 8) * 2 + (b >= 8);
    unsigned pp = w == 16 ? 1 : (op >> 10) & 3, map = (op >> 8) & 3;
    if (tuple) {
        /* EVEX.512.W1 subset, registers 0..15. The disp8 unit depends on
           the memory operand, not on the destination vector length. */
        x_put(c, 0x62, 1);
        x_put(c, ((~rex & 7) << 5) | 0x10 | map, 1);
        x_put(c, 0x84 | ((15 - v) << 3) | pp, 1);
        x_put(c, 0x48 | mask, 1);
    } else if (v < 0) {
        if (high && (rex || bare)) { c->error = X_BAD; return; }
        if (pp) x_put(c, pp == 1 ? 0x66 : pp == 2 ? 0xf3 : 0xf2, 1);
        if (rex || bare) x_put(c, 0x40 | rex, 1);
        if (map) x_put(c, 0x0f, 1);
        if (map > 1) x_put(c, map == 2 ? 0x38 : 0x3a, 1);
    } else {
        unsigned last = (15 - v) * 8 + (w == 256) * 4 + pp;
        if (map == 1 && !(rex & 11)) x_put(c, 0xc5 | ((last | ((~rex & 4) << 5)) << 8), 2);
        else {
            x_put(c, 0xc4 | ((((~rex & 7) << 5) | map) << 8), 2);
            x_put(c, last | ((rex & 8) << 4), 1);
        }
    }
    x_put(c, op, 1);
    unsigned mid = (r & 7) * 8;
    if (!mem) x_put(c, 0xc0 | mid | (b & 7), 1);
    else if (b == X_RIP) {
        x_put(c, mid | 5, 1);
        if (m.target) x_ref(c, m.target, m.disp, 4, bytes);
        else x_put(c, m.disp, 4);
    } else {
        int sib = b == X_NONE || (b & 7) == 4 || i != X_NONE;
        int unit = tuple ? tuple : 1;
        int small = !(m.disp % unit) && x_i8(m.disp / unit);
        int mod = b == X_NONE || (!m.disp && (b & 7) != 5) ? 0 : small ? 1 : 2;
        x_put(c, mod * 64 | mid | (sib ? 4 : b & 7), 1);
        if (sib) {
            int ss = m.scale == 8 ? 3 : m.scale == 4 ? 2 : m.scale == 2;
            x_put(c, ss * 64 | (i < 0 ? 4 : i & 7) * 8 | (b < 0 ? 5 : b & 7), 1);
        }
        if (mod == 1) x_put(c, m.disp / unit, 1);
        else if (mod || b == X_NONE) x_put(c, m.disp, 4);
    }
    x_put(c, imm, bytes);
}

X_ENCODE void x_form(XCode *c, unsigned op, int rw, int r, int mw, XRM m,
                     int v, uint64_t imm, int bytes) {
    x_encode(c, op, rw, r, mw, m, v, imm, bytes, 0, 0);
}

enum XAlu { X_ADD, X_OR, X_ADC, X_SBB, X_AND, X_SUB, X_XOR, X_CMP, X_MOV, X_TEST, X_XCHG };
/* store=0: reg <- r/m, store=1: r/m <- reg. TEST and XCHG encode r/m first. */
X_ENCODE void x_alu(XCode *c, enum XAlu op, int w, int r, XRM m, int store) {
    if ((unsigned)op > X_XCHG || !x_bits(w)) { c->error = X_BAD; return; }
    int base = op == X_MOV ? 0x88 : op == X_TEST ? 0x84 : op == X_XCHG ? 0x86 : op * 8;
    x_form(c, base + (w != 8) + 2 * (!store && op <= X_MOV), w, r, w, m, -1, 0, 0);
}
X_ENCODE void x_imm(XCode *c, enum XAlu op, int w, XRM m, int64_t val) {
    if ((unsigned)op > X_TEST || !x_bits(w)) { c->error = X_BAD; return; }
    if (w < 64 && (val < -(INT64_C(1) << (w - 1)) || val >= (INT64_C(1) << w))) {
        c->error = X_RANGE; return;
    }
    if (op == X_MOV && !m.scale && (w != 64 || !x_i32(val))) {
        int r = m.base;
        if (!x_reg(r, w)) { c->error = X_BAD; return; }
        if (w == 16) x_put(c, 0x66, 1);
        if (r < X_AH && (w == 64 || r >= 8 || (w == 8 && r >= 4)))
            x_put(c, 0x40 | (w == 64) * 8 | (r >= 8), 1);
        x_put(c, (w == 8 ? 0xb0 : 0xb8) | (r >= X_AH ? r - 12 : r & 7), 1);
        x_put(c, val, w / 8); return;
    }
    if (w == 64 && !x_i32(val)) { c->error = X_RANGE; return; }
    int small = op < X_MOV && w != 8 && x_i8(val);
    int base = op == X_MOV ? 0xc6 : op == X_TEST ? 0xf6 : small ? 0x82 : 0x80;
    x_form(c, base + (w != 8), 0, op < X_MOV ? op : 0, w, m, -1, val,
           small ? 1 : w == 64 ? 4 : w / 8);
}
enum XUnary { X_INC, X_DEC, X_NOT, X_NEG, X_MUL, X_IMUL, X_DIV, X_IDIV };
X_ENCODE void x_unary(XCode *c, enum XUnary op, int w, XRM m) {
    if (!x_bits(w) || (unsigned)op > X_IDIV) { c->error = X_BAD; return; }
    x_form(c, (op < X_NOT ? 0xfe : 0xf6) + (w != 8), 0, op, w, m, -1, 0, 0);
}
enum XShift { X_CL = -1, X_ROL, X_ROR, X_RCL, X_RCR, X_SHL, X_SHR, X_SAR = 7 };
X_ENCODE void x_shift(XCode *c, int op, int w, XRM m, int count) {
    if (!x_bits(w) || (unsigned)op > X_SAR || op == 6 || count < X_CL || count > 255) {
        c->error = X_BAD; return;
    }
    int base = count == X_CL ? 0xd2 : count == 1 ? 0xd0 : 0xc0;
    x_form(c, base + (w != 8), 0, op, w, m, -1, count, base == 0xc0);
}
/* BMI2 shifts use VEX.vvvv for the count register and leave flags alone. */
X_ENCODE void x_bmi_shift(XCode *c, enum XShift op, int w, int dst, XRM src, int count) {
    if ((w != 32 && w != 64) || !x_reg(count, w) ||
        (op != X_SHL && op != X_SHR && op != X_SAR)) { c->error = X_BAD; return; }
    x_form(c, op == X_SHL ? 0x6f7 : op == X_SHR ? 0xef7 : 0xaf7,
           w, dst, w, src, count, 0, 0);
}
X_ENCODE void x_extend(XCode *c, int sign, int w, int r, int from, XRM m) {
    if (!x_bits(w) || !x_bits(from) || from >= w || (!sign && from == 32)) {
        c->error = X_BAD; return;
    }
    int op = from == 32 ? 0x63 : (sign ? 0x1be : 0x1b6) + (from == 16);
    x_form(c, op, w, r, from, m, -1, 0, 0);
}
X_ENCODE void x_lea(XCode *c, int w, int r, XRM m) {
    if (!x_bits(w) || w == 8 || !m.scale) { c->error = X_BAD; return; }
    x_form(c, 0x8d, w, r, w, m, -1, 0, 0);
}
X_ENCODE void x_imul(XCode *c, int w, int r, XRM m) {
    if (!x_bits(w) || w == 8) { c->error = X_BAD; return; }
    x_form(c, 0x1af, w, r, w, m, -1, 0, 0);
}
X_ENCODE void x_imuli(XCode *c, int w, int r, XRM m, int32_t k) {
    if (!x_bits(w) || w == 8) { c->error = X_BAD; return; }
    if (w == 16 && (k < INT16_MIN || k > UINT16_MAX)) { c->error = X_RANGE; return; }
    x_form(c, x_i8(k) ? 0x6b : 0x69, w, r, w, m, -1, k, x_i8(k) ? 1 : w == 16 ? 2 : 4);
}

enum XCond { X_O, X_NO, X_B, X_AE, X_E, X_NE, X_BE, X_A, X_S, X_NS, X_P, X_NP,
             X_L, X_GE, X_LE, X_G, X_JMP, X_CALL };
X_ENCODE void x_set(XCode *c, int cc, XRM m) {
    if ((unsigned)cc >= X_JMP) { c->error = X_BAD; return; }
    x_form(c, 0x190 + cc, 0, 0, 8, m, -1, 0, 0);
}
X_ENCODE void x_cmov(XCode *c, int cc, int w, int r, XRM m) {
    if ((unsigned)cc >= X_JMP || !x_bits(w) || w == 8) { c->error = X_BAD; return; }
    x_form(c, 0x140 + cc, w, r, w, m, -1, 0, 0);
}
static inline void x_branch(XCode *c, int cc, const XLabel *l, int rel8) {
    if ((unsigned)cc > X_CALL || (cc == X_CALL && rel8)) { c->error = X_BAD; return; }
    if (cc >= X_JMP) x_put(c, cc == X_CALL ? 0xe8 : rel8 ? 0xeb : 0xe9, 1);
    else if (rel8) x_put(c, 0x70 + cc, 1);
    else x_put(c, 0x0f | ((0x80 + cc) << 8), 2);
    x_ref(c, l, 0, rel8 ? 1 : 4, 0);
}
X_ENCODE void x_indirect(XCode *c, int op, XRM m) {
    if (op != X_JMP && op != X_CALL) { c->error = X_BAD; return; }
    x_form(c, 0xff, 0, op == X_JMP ? 4 : 2, 32, m, -1, 0, 0);
}
X_ENCODE void x_stack(XCode *c, int pop, int w, XRM m) {
    if (w != 16 && w != 64) { c->error = X_BAD; return; }
    if (m.scale) x_form(c, pop ? 0x8f : 0xff, 0, pop ? 0 : 6, w == 16 ? 16 : 32, m, -1, 0, 0);
    else {
        if (!x_reg(m.base, w)) { c->error = X_BAD; return; }
        if (w == 16) x_put(c, 0x66, 1);
        if (m.base >= 8) x_put(c, 0x41, 1);
        x_put(c, (pop ? 0x58 : 0x50) | (m.base & 7), 1);
    }
}
static inline void x_pushi(XCode *c, int32_t v) {
    x_put(c, x_i8(v) ? 0x6a : 0x68, 1);
    x_put(c, v, x_i8(v) ? 1 : 4);
}
enum XSimple { X_RET = 0xc3, X_LEAVE = 0xc9, X_SYSCALL = 0x050f, X_NOP = 0x90,
    X_MOVSB = 0xa4f3, X_STOSB = 0xaaf3, X_UD2 = 0x0b0f, X_CLC = 0xf8, X_STC = 0xf9,
    X_CBW = 0x9866, X_CWDE = 0x98,
    X_CDQE = 0x9848, X_CWD = 0x9966, X_CDQ = 0x99, X_CQO = 0x9948, X_VZEROUPPER = 0x77f8c5 };
static inline void x_simple(XCode *c, enum XSimple op) {
    x_put(c, op, op > 65535 ? 3 : op > 255 ? 2 : 1);
}

X_ENCODE void x_bts(XCode *c, int w, XRM dst, unsigned bit) {
    if (!x_bits(w) || w == 8 || bit > 255) { c->error = X_BAD; return; }
    x_form(c, 0x1ba, 0, 5, w, dst, -1, bit, 1);
}
#endif
