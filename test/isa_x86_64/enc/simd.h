#ifndef BLADE_SIMD_H
#define BLADE_SIMD_H
#include "x64.h"

/* vl=0: legacy XMM, vl=128 or 256: VEX. For binary ops, left is dst on
   legacy and the first source on VEX. Pass left=0 for two-operand ops.
   Stores and extracts put the r/m operand first, with r the source. */
enum XVec {
    XV_LEGACY = 0x20000,
    XV_PSHUFB = 0x20600, XV_PALIGNR = 0x2270f, XV_PBLENDW = 0x2270e,
    XV_SHA256RNDS2 = 0x202cb, XV_SHA256MSG1 = 0x202cc, XV_SHA256MSG2 = 0x202cd,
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
    XV_VEXTRACTI128 = 0x17739, XV_VINSERTI128 = 0x16738, XV_VBROADCASTI128 = 0x1565a
};
static inline int x_vl(int vl) { return vl == 0 || vl == 128 || vl == 256; }
X_ENCODE void x_vec(XCode *c, enum XVec op, int vl, int r, int left, XRM m, unsigned imm) {
    int two = op & XV_TWO;
    if (!x_vl(vl) || ((op & XV_LEGACY) && vl) || ((op & XV_VEX) && !vl) || ((op & XV_128) && vl == 256) ||
        ((op & XV_256) && vl != 256) || !x_reg(left, 128) || (two && left) ||
        (!two && !vl && left != r) || imm > ((op & XV_IMM) ? 255u : 0u) ||
        (op == XV_VBROADCASTI128 && !m.scale) ||
        (m.scale && (op == XV_PMOVMSKB || op == XV_MOVMSKPS || op == XV_MOVMSKPD))) {
        c->error = X_BAD; return;
    }
    x_form(c, op, vl ? vl : 128, r, 128, m, vl ? left : -1, imm, !!(op & XV_IMM));
}
X_ENCODE void x_cvtsi2ss(XCode *c, int w, int dst, XRM src) {
    if (w != 32 && w != 64) { c->error = X_BAD; return; }
    x_form(c, 0x92a, w, dst, w, src, -1, 0, 0);
}
/* Immediate packed shifts encode the VEX destination in vvvv. */
X_ENCODE void x_vshift(XCode *c, enum XVec op, int vl, int dst, int src, unsigned count) {
    int byte = op & 0xff;
    if (!x_vl(vl) || !x_reg(dst, 128) || (!vl && dst != src) || count > 255 ||
        !((op >= XV_PSRLW && op <= XV_PSRLQ) || (op >= XV_PSRAW && op <= XV_PSRAD) ||
          (op >= XV_PSLLW && op <= XV_PSLLQ))) { c->error = X_BAD; return; }
    x_form(c, 0x570 | (byte & 3), 0, (byte >> 4) * 2 - 24, vl ? vl : 128, xr(src),
           vl ? dst : -1, count, 1);
}
X_ENCODE void x_movd(XCode *c, int vex, int w, int xmm, XRM gp, int store) {
    if (w != 32 && w != 64) { c->error = X_BAD; return; }
    x_form(c, store ? 0x57e : 0x56e, w, xmm, w, gp, vex ? 0 : -1, 0, 0);
}

/* The partition loop uses only unmasked loads, unsigned comparisons and
   masked memory compression. No register destinations above ZMM15. */
enum XPartition { X_BROADCASTQ = 0x659, X_LOADQ = 0x96f, X_COMPRESSQ = 0x68b };
X_ENCODE void x_zmem(XCode *c, enum XPartition op, int z, int mask, XRM mem) {
    if (!mem.scale || (unsigned)mask > 7 || (op != X_COMPRESSQ &&
        (mask || (op != X_LOADQ && op != X_BROADCASTQ)))) { c->error = X_BAD; return; }
    x_encode(c, op, 512, z, 512, mem, 0, 0, 0, op == X_LOADQ ? 64 : 8, mask);
}
X_ENCODE void x_cmplt_uq(XCode *c, int dst, int mask, int a, int b) {
    if ((unsigned)dst > 7 || (unsigned)mask > 7 || !x_reg(a, 512)) { c->error = X_BAD; return; }
    x_encode(c, 0x71e, 512, dst, 512, xr(b), a, 1, 1, 8, mask);
}
enum XMask { X_KNOTW = 0x144, X_KXORW = 0x147, X_TO_K = 0x192, X_FROM_K = 0x193 };
X_ENCODE void x_kword(XCode *c, enum XMask op, int dst, int left, int src) {
    if ((op != X_KNOTW && op != X_KXORW && op != X_TO_K && op != X_FROM_K) ||
        (unsigned)left > 7 || (op != X_KXORW && left) ||
        (op != X_FROM_K && (unsigned)dst > 7) || (op != X_TO_K && (unsigned)src > 7)) {
        c->error = X_BAD; return;
    }
    x_form(c, op, op == X_KXORW ? 256 : 128, dst, 128, xr(src), left, 0, 0);
}
#endif
