#ifndef BLADE_EMIT_H
#define BLADE_EMIT_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

enum XSection { X_TEXT, X_RODATA, X_DATA, X_BSS };
/* PC-relative fields are based at the end of the 4-byte displacement.
   X_REL32 requires a code target, X_RIP32 accepts any symbol. X_ABS64 writes
   the target address plus addend. Sites must be sorted and disjoint. */
enum XKind { X_REL32, X_RIP32, X_ABS64 };
typedef struct {
    enum XKind kind;
    uint32_t offset;
    const char *target;
    int64_t addend;
} XReloc;

/* Each symbol owns its section fragment. A null byte pointer is required
   for X_BSS. Local symbols shadow exports in the defining module only. */
typedef struct {
    const char *name;
    enum XSection section;
    bool local;
    uint32_t align, length;
    const uint8_t *bytes;
    const XReloc *relocs;
    uint32_t count;
} XSymbol;
typedef struct { const XSymbol *symbols; size_t count; } XModule;

enum XLinkError {
    X_LINK_OK, X_TOO_MANY, X_BAD_SYMBOL, X_DUPLICATE, X_NO_ENTRY, X_UNDEFINED,
    X_BAD_RELOC, X_OUT_OF_RANGE, X_NO_SPACE
};
enum { X_MAX_SYMBOLS = 4096 };
typedef struct {
    const XSymbol *def;
    uint64_t address, file_offset; /* address 0: dead, UINT64_MAX offset: X_BSS */
    int module;
    bool live;
} XPlacement;
typedef struct {
    size_t size, count, live;
    uint64_t input_bytes, dead_bytes, dead_bss;
    XPlacement map[X_MAX_SYMBOLS]; /* flattened input order */
} XLayout;

/* On X_LINK_OK, image[0..layout->size) is the complete Linux executable.
   Inputs, image and layout must not alias; ignore outputs on error. */
enum XLinkError x_elf(const XModule *modules, size_t n, uint8_t *image,
                      size_t capacity, XLayout *layout);

/* Caller owns all storage. Zero-initialize labels and keep them alive until
   x_define resolves local branches. Offsets are fragment-relative in bytes. */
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
    XReloc *refs;
    uint32_t maxref, nref;
    XSymbol *defs;
    uint32_t maxdef, ndef, first;
    enum { X_SUCCESS, X_FULL, X_BAD, X_RANGE, X_UNBOUND, X_DUP } error;
} XCode;

static inline XCode x_init(uint8_t *buf, uint32_t cap, XFix *fix, uint32_t count,
                           XReloc *refs, uint32_t nref, XSymbol *defs, uint32_t ndef) {
    return (XCode){.data = buf, .cap = cap, .fix = fix, .maxfix = count,
                   .refs = refs, .maxref = nref, .defs = defs, .maxdef = ndef,
                   .error = (!buf && cap) || (!fix && count) || (!refs && nref) ||
                            (!defs && ndef) ? X_BAD : X_SUCCESS};
}
static inline void x_le(uint8_t *p, uint64_t v, unsigned n) {
    for (unsigned i = 0; i < n; ++i, v >>= 8) p[i] = (uint8_t)v;
}
static inline void x_put(XCode *c, uint64_t v, unsigned n) {
    if (c->error) return;
    if (n > c->cap - c->n) { c->error = X_FULL; return; }
    if (n) x_le(c->data + c->n, v, n);
    c->n += n;
}
static inline void x_bytes(XCode *c, const void *src, uint32_t n) {
    if (c->error) return;
    if (n > c->cap - c->n) { c->error = X_FULL; return; }
    if (!src && n) { c->error = X_BAD; return; }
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
    if (!f.target || (f.width != 1 && f.width != 4) || f.pos > c->n || f.width > c->n-f.pos) {
        c->error = X_BAD; return;
    }
    if (!f.target->bound) { c->error = X_UNBOUND; return; }
    int64_t v = (int64_t)f.target->pos + f.add - f.pos - f.width - f.tail;
    if (f.width == 1 ? !x_i8(v) : !x_i32(v)) c->error = X_RANGE;
    else x_le(c->data + f.pos, v, f.width);
}
/* RIP is the end of the entire instruction, including any trailing immediate. */
static inline void x_ref(XCode *c, const XLabel *l, int32_t add, int width, int tail) {
    if (c->error) return;
    if (!l || (width != 1 && width != 4) || (unsigned)tail > 255) { c->error = X_BAD; return; }
    XFix f = {l, add, c->n, width, tail};
    x_put(c, 0, width);
    if (c->error) return;
    if (l->bound) x_patch(c, f);
    else if (c->nfix == c->maxfix) c->error = X_FULL;
    else c->fix[c->nfix++] = f;
}
static inline int x_resolve(XCode *c) {
    for (uint32_t i = 0; !c->error && i < c->nfix; ++i) x_patch(c, c->fix[i]);
    c->nfix = 0;
    return !c->error;
}

enum { X_RIP = -2, X_NONE, X_AX, X_CX, X_DX, X_BX, X_SP, X_BP, X_SI, X_DI,
       X_R8, X_R9, X_R10, X_R11, X_R12, X_R13, X_R14, X_R15, X_AH, X_CH, X_DH, X_BH };
typedef struct { int base, index, scale; int32_t disp; const XLabel *target; const char *name; } XRM;
static inline XRM xr(int r) { return (XRM){r, X_NONE, 0, 0, 0, 0}; }
static inline XRM xm(int b, int32_t d) { return (XRM){b, X_NONE, 1, d, 0, 0}; }
static inline XRM xs(int b, int i, int scale, int32_t d) { return (XRM){b, i, scale ? scale : -1, d, 0, 0}; }
static inline XRM xip(const XLabel *l, int32_t d) { return (XRM){X_RIP, X_NONE, 1, d, l, 0}; }
static inline XRM xsym(const char *name, int32_t add) {
    return (XRM){X_RIP, X_NONE, 1, add, 0, name ? name : ""};
}
static inline void x_reloc(XCode *c, enum XKind kind, const char *name, int64_t add) {
    if (c->error) return;
    if (!name || !*name || (unsigned)kind > X_ABS64) { c->error = X_BAD; return; }
    if (c->nref == c->maxref) { c->error = X_FULL; return; }
    c->refs[c->nref++] = (XReloc){kind, c->n, name, add};
    x_put(c, 0, kind == X_ABS64 ? 8 : 4);
}
static inline void x_call(XCode *c, const char *target) {
    x_put(c, 0xe8, 1);
    x_reloc(c, X_REL32, target, 0);
}
static inline int x_bits(int w) { return w == 8 || w == 16 || w == 32 || w == 64; }
static inline int x_reg(int r, int w) { return (unsigned)r < (w == 8 ? 20u : 16u); }

/* Opcode descriptor: pp:map:opcode, with VEX pp and m-mmmm values. v=-1
   selects legacy prefixes. A zero register width denotes an opcode extension. */
static inline void x_form(XCode *c, unsigned op, int rw, int r, int mw, XRM m,
                          int v, uint64_t imm, int bytes) {
    int b = m.base, i = m.index, mem = m.scale != 0, w = rw ? rw : mw;
    if (c->error) return;
    if (v > 15 || (unsigned)bytes > 8 || !x_reg(r, rw) || (!mem && !x_reg(b, mw)) ||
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
    if (v < 0) {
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
        if (m.name) x_reloc(c, X_RIP32, m.name, (int64_t)m.disp - bytes);
        else if (m.target) x_ref(c, m.target, m.disp, 4, bytes);
        else x_put(c, m.disp, 4);
    } else {
        int sib = b == X_NONE || (b & 7) == 4 || i != X_NONE;
        int mod = b == X_NONE || (!m.disp && (b & 7) != 5) ? 0 : x_i8(m.disp) ? 1 : 2;
        x_put(c, mod * 64 | mid | (sib ? 4 : b & 7), 1);
        if (sib) {
            int ss = m.scale == 8 ? 3 : m.scale == 4 ? 2 : m.scale == 2;
            x_put(c, ss * 64 | (i < 0 ? 4 : i & 7) * 8 | (b < 0 ? 5 : b & 7), 1);
        }
        if (mod || b == X_NONE) x_put(c, m.disp, mod == 1 ? 1 : 4);
    }
    x_put(c, imm, bytes);
}

enum XAlu { X_ADD, X_OR, X_ADC, X_SBB, X_AND, X_SUB, X_XOR, X_CMP, X_MOV, X_TEST, X_XCHG };
/* store=0: reg <- r/m, store=1: r/m <- reg. TEST and XCHG encode r/m first. */
static inline void x_alu(XCode *c, enum XAlu op, int w, int r, XRM m, int store) {
    if ((unsigned)op > X_XCHG || !x_bits(w)) { c->error = X_BAD; return; }
    int base = op == X_MOV ? 0x88 : op == X_TEST ? 0x84 : op == X_XCHG ? 0x86 : op * 8;
    x_form(c, base + (w != 8) + 2 * (!store && op <= X_MOV), w, r, w, m, -1, 0, 0);
}
static inline void x_imm(XCode *c, enum XAlu op, int w, XRM m, int64_t val) {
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
static inline void x_unary(XCode *c, enum XUnary op, int w, XRM m) {
    if (!x_bits(w) || (unsigned)op > X_IDIV) { c->error = X_BAD; return; }
    x_form(c, (op < X_NOT ? 0xfe : 0xf6) + (w != 8), 0, op, w, m, -1, 0, 0);
}
enum XShift { X_CL = -1, X_ROL, X_ROR, X_RCL, X_RCR, X_SHL, X_SHR, X_SAR = 7 };
static inline void x_shift(XCode *c, int op, int w, XRM m, int count) {
    if (!x_bits(w) || (unsigned)op > X_SAR || op == 6 || count < X_CL || count > 255) {
        c->error = X_BAD; return;
    }
    int base = count == X_CL ? 0xd2 : count == 1 ? 0xd0 : 0xc0;
    x_form(c, base + (w != 8), 0, op, w, m, -1, count, base == 0xc0);
}
static inline void x_extend(XCode *c, int sign, int w, int r, int from, XRM m) {
    if (!x_bits(w) || !x_bits(from) || from >= w || (!sign && from == 32)) {
        c->error = X_BAD; return;
    }
    int op = from == 32 ? 0x63 : (sign ? 0x1be : 0x1b6) + (from == 16);
    x_form(c, op, w, r, from, m, -1, 0, 0);
}
static inline void x_lea(XCode *c, int w, int r, XRM m) {
    if (!x_bits(w) || w == 8 || !m.scale) { c->error = X_BAD; return; }
    x_form(c, 0x8d, w, r, w, m, -1, 0, 0);
}
static inline void x_imul(XCode *c, int w, int r, XRM m) {
    if (!x_bits(w) || w == 8) { c->error = X_BAD; return; }
    x_form(c, 0x1af, w, r, w, m, -1, 0, 0);
}
static inline void x_imuli(XCode *c, int w, int r, XRM m, int32_t k) {
    if (!x_bits(w) || w == 8) { c->error = X_BAD; return; }
    if (w == 16 && (k < INT16_MIN || k > UINT16_MAX)) { c->error = X_RANGE; return; }
    x_form(c, x_i8(k) ? 0x6b : 0x69, w, r, w, m, -1, k, x_i8(k) ? 1 : w == 16 ? 2 : 4);
}

enum XCond { X_O, X_NO, X_B, X_AE, X_E, X_NE, X_BE, X_A, X_S, X_NS, X_P, X_NP,
             X_L, X_GE, X_LE, X_G, X_JMP, X_CALL };
static inline void x_set(XCode *c, int cc, XRM m) {
    if ((unsigned)cc >= X_JMP) { c->error = X_BAD; return; }
    x_form(c, 0x190 + cc, 0, 0, 8, m, -1, 0, 0);
}
static inline void x_cmov(XCode *c, int cc, int w, int r, XRM m) {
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
static inline void x_indirect(XCode *c, int op, XRM m) {
    if (op != X_JMP && op != X_CALL) { c->error = X_BAD; return; }
    x_form(c, 0xff, 0, op == X_JMP ? 4 : 2, 32, m, -1, 0, 0);
}
static inline void x_stack(XCode *c, int pop, int w, XRM m) {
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
static inline void x_bswap(XCode *c, int w, int r) {
    if ((w != 32 && w != 64) || !x_reg(r,w)) { c->error = X_BAD; return; }
    if (w == 64 || r >= 8) x_put(c, 0x40 | (w == 64)*8 | (r >= 8), 1);
    x_put(c, 0x0f | ((0xc8 + (r & 7)) << 8), 2);
}
enum XSimple { X_REP_MOVSB = 0xa4f3, X_REP_STOSB = 0xaaf3,
    X_RET = 0xc3, X_LEAVE = 0xc9, X_SYSCALL = 0x050f, X_NOP = 0x90,
    X_UD2 = 0x0b0f, X_CLC = 0xf8, X_STC = 0xf9, X_CBW = 0x9866, X_CWDE = 0x98,
    X_CDQE = 0x9848, X_CWD = 0x9966, X_CDQ = 0x99, X_CQO = 0x9948, X_VZEROUPPER = 0x77f8c5 };
static inline void x_simple(XCode *c, enum XSimple op) {
    x_put(c, op, op > 65535 ? 3 : op > 255 ? 2 : 1);
}



/* vl=0: legacy SSE2, vl=128 or 256: VEX. For binary ops, left is dst on
   legacy and the first source on VEX. Pass left=0 for two-operand ops.
   Stores and extracts put the r/m operand first, with r the source. */
enum XVec {
    XV_TWO = 0x1000, XV_IMM = 0x2000, XV_VEX = 0x4000, XV_128 = 0x8000, XV_256 = 0x10000,
    XV_MOVUPS = 0x1110, XV_MOVUPS_ST = 0x1111, XV_MOVAPS = 0x1128, XV_MOVAPS_ST = 0x1129,
    XV_MOVUPD = 0x1510, XV_MOVUPD_ST = 0x1511, XV_MOVAPD = 0x1528, XV_MOVAPD_ST = 0x1529,
    XV_MOVDQA = 0x156f, XV_MOVDQA_ST = 0x157f, XV_MOVDQU = 0x196f, XV_MOVDQU_ST = 0x197f,
    XV_ADDPS = 0x158, XV_SUBPS = 0x15c, XV_MULPS = 0x159, XV_DIVPS = 0x15e,
    XV_ADDPD = 0x558, XV_SUBPD = 0x55c, XV_MULPD = 0x559, XV_DIVPD = 0x55e,
    XV_ADDSS = 0x8958, XV_SUBSS = 0x895c, XV_MULSS = 0x8959, XV_DIVSS = 0x895e,
    XV_ADDSD = 0x8d58, XV_SUBSD = 0x8d5c, XV_MULSD = 0x8d59, XV_DIVSD = 0x8d5e,
    XV_MINPS = 0x15d, XV_MAXPS = 0x15f, XV_MINPD = 0x55d, XV_MAXPD = 0x55f,
    XV_SQRTPS = 0x1151, XV_SQRTPD = 0x1551, XV_ANDPS = 0x154, XV_ORPS = 0x156,
    XV_XORPS = 0x157, XV_ANDNPS = 0x155, XV_ANDPD = 0x554, XV_ORPD = 0x556,
    XV_XORPD = 0x557, XV_ANDNPD = 0x555, XV_MOVMSKPS = 0x1150, XV_MOVMSKPD = 0x1550,
    XV_SHUFPS = 0x21c6, XV_SHUFPD = 0x25c6, XV_PSHUFD = 0x3570, XV_PSHUFHW = 0x3970,
    XV_PSHUFLW = 0x3d70, XV_PAND = 0x5db, XV_PANDN = 0x5df, XV_POR = 0x5eb, XV_PXOR = 0x5ef,
    XV_PADDB = 0x5fc, XV_PADDW = 0x5fd, XV_PADDD = 0x5fe, XV_PADDQ = 0x5d4,
    XV_PSUBB = 0x5f8, XV_PSUBW = 0x5f9, XV_PSUBD = 0x5fa, XV_PSUBQ = 0x5fb,
    XV_PADDSB = 0x5ec, XV_PADDSW = 0x5ed, XV_PADDUSB = 0x5dc, XV_PADDUSW = 0x5dd,
    XV_PSUBSB = 0x5e8, XV_PSUBSW = 0x5e9, XV_PSUBUSB = 0x5d8, XV_PSUBUSW = 0x5d9,
    XV_PCMPEQB = 0x574, XV_PCMPEQW = 0x575, XV_PCMPEQD = 0x576, XV_PMOVMSKB = 0x15d7,
    XV_PCMPGTB = 0x564, XV_PCMPGTW = 0x565, XV_PCMPGTD = 0x566, XV_PMADDWD = 0x5f5,
    XV_PMULUDQ = 0x5f4, XV_PMULLW = 0x5d5, XV_PMULHW = 0x5e5, XV_PMULHUW = 0x5e4,
    XV_PACKSSWB = 0x563, XV_PACKSSDW = 0x56b, XV_PACKUSWB = 0x567,
    XV_PUNPCKLBW = 0x560, XV_PUNPCKLWD = 0x561, XV_PUNPCKLDQ = 0x562, XV_PUNPCKLQDQ = 0x56c,
    XV_PUNPCKHBW = 0x568, XV_PUNPCKHWD = 0x569, XV_PUNPCKHDQ = 0x56a, XV_PUNPCKHQDQ = 0x56d,
    XV_PSRLW = 0x5d1, XV_PSRLD = 0x5d2, XV_PSRLQ = 0x5d3, XV_PSRAW = 0x5e1, XV_PSRAD = 0x5e2,
    XV_PSLLW = 0x5f1, XV_PSLLD = 0x5f2, XV_PSLLQ = 0x5f3,
    XV_VPMULLD = 0x4640, XV_VPCMPEQQ = 0x4629, XV_VPCMPGTQ = 0x4637, XV_VPSHUFB = 0x4600,
    XV_VPSLLVD = 0x4647, XV_VPSRLVD = 0x4645, XV_VPSRAVD = 0x4646, XV_VPALIGNR = 0x670f,
    XV_VPBROADCASTB = 0x5678, XV_VPBROADCASTW = 0x5679, XV_VPBROADCASTD = 0x5658,
    XV_VPBROADCASTQ = 0x5659, XV_VPERMD = 0x14636, XV_VPERM2I128 = 0x16746,
    XV_VEXTRACTI128 = 0x17739, XV_VINSERTI128 = 0x16738
};
static inline int x_vl(int vl) { return vl == 0 || vl == 128 || vl == 256; }
static inline void x_vec(XCode *c, enum XVec op, int vl, int r, int left, XRM m, unsigned imm) {
    int two = op & XV_TWO;
    if (!x_vl(vl) || ((op & XV_VEX) && !vl) || ((op & XV_128) && vl == 256) ||
        ((op & XV_256) && vl != 256) || !x_reg(left, 128) || (two && left) ||
        (!two && !vl && left != r) || imm > ((op & XV_IMM) ? 255u : 0u) ||
        (m.scale && (op == XV_PMOVMSKB || op == XV_MOVMSKPS || op == XV_MOVMSKPD))) {
        c->error = X_BAD; return;
    }
    x_form(c, op, vl ? vl : 128, r, 128, m, vl ? left : -1, imm, !!(op & XV_IMM));
}
/* Immediate packed shifts encode the VEX destination in vvvv. */
static inline void x_vshift(XCode *c, enum XVec op, int vl, int dst, int src, unsigned count) {
    int byte = op & 0xff;
    if (!x_vl(vl) || !x_reg(dst, 128) || (!vl && dst != src) || count > 255 ||
        !((op >= XV_PSRLW && op <= XV_PSRLQ) || (op >= XV_PSRAW && op <= XV_PSRAD) ||
          (op >= XV_PSLLW && op <= XV_PSLLQ))) { c->error = X_BAD; return; }
    x_form(c, 0x570 | (byte & 3), 0, (byte >> 4) * 2 - 24, vl ? vl : 128, xr(src),
           vl ? dst : -1, count, 1);
}
static inline void x_movd(XCode *c, int vex, int w, int xmm, XRM gp, int store) {
    if (w != 32 && w != 64) { c->error = X_BAD; return; }
    x_form(c, store ? 0x57e : 0x56e, w, xmm, w, gp, vex ? 0 : -1, 0, 0);
}

/* Finalize a fragment. Bytes and external references advance monotonically;
   labels are fragment-local, so the scratch fixup array is immediately reusable.
   All buffers and symbol names must remain valid until x_elf returns. */
static inline void x_define(XCode *c, const char *name, enum XSection section,
                            bool local, uint32_t align, uint32_t bss_size) {
    if (!x_resolve(c)) return;
    if (c->ndef == c->maxdef) { c->error = X_FULL; return; }
    if (section == X_BSS ? !bss_size || c->n : bss_size || !c->n) {
        c->error = X_BAD; return;
    }
    c->defs[c->ndef++] = (XSymbol){name, section, local, align, bss_size ? bss_size : c->n,
                                  bss_size ? NULL : c->data, c->refs, c->nref};
    if (c->n) c->data += c->n;
    if (c->nref) c->refs += c->nref;
    c->cap -= c->n;
    c->maxref -= c->nref;
    c->n = c->nref = 0;
}
static inline void x_function(XCode *c, const char *name) {
    x_define(c, name, X_TEXT, false, 1, 0);
}
static inline XModule x_module(XCode *c) {
    if (!c->error && (c->n || c->first == c->ndef)) c->error = X_BAD;
    if (c->error) return (XModule){NULL, 1};
    XModule m = {c->defs+c->first, c->ndef-c->first};
    c->first = c->ndef;
    return m;
}

/* Emit _start, Linux syscall functions and buffered I/O. The caller defines
   blade_main(argc,argv,envp). Only reachable functions enter the ELF. */
XModule x_linux(XCode *c);
#endif
