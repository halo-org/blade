#include "a64.h"

enum Format { HALF, THREE, COMPARE, SELECT, IMM, TEST, ADDRESS, MEM, JUMP, COND, LINK, TRAP };
static const struct { uint32_t base; enum Format fmt; } ops[OP_COUNT] = {
    [MOVZ] = {0xd2800000, HALF}, [MOVK] = {0xf2800000, HALF},
    [ADD]  = {0x8b000000, THREE}, [SUB]  = {0xcb000000, THREE},
    [ADDS] = {0xab000000, THREE}, [SUBS] = {0xeb000000, THREE},
    [MUL]  = {0x9b007c00, THREE}, [UDIV] = {0x9ac00800, THREE},
    [SDIV] = {0x9ac00c00, THREE}, [AND]  = {0x8a000000, THREE},
    [ORR]  = {0xaa000000, THREE}, [EOR]  = {0xca000000, THREE},
    [LSL]  = {0x9ac02000, THREE}, [LSR]  = {0x9ac02400, THREE},
    [ASR]  = {0x9ac02800, THREE}, [CMP]  = {0xeb00001f, COMPARE},
    [CSEL] = {0x9a800000, SELECT},
    [ADDI] = {0x91000000, IMM}, [SUBI]  = {0xd1000000, IMM},
    [ADDSI]= {0xb1000000, IMM}, [SUBSI] = {0xf1000000, IMM},
    [CMPI] = {0xf100001f, TEST}, [ADR]  = {0x10000000, ADDRESS},
    [LDR]  = {0xf9400000, MEM}, [STR]   = {0xf9000000, MEM},
    [LDRB] = {0x39400000, MEM}, [STRB]  = {0x39000000, MEM},
    [B]    = {0x14000000, JUMP}, [BL]   = {0x94000000, JUMP},
    [BCOND]= {0x54000000, COND}, [RET]  = {0xd65f0000, LINK},
    [SVC]  = {0xd4000001, TRAP},
    [VADD4S] = {0x4ea08400, THREE}, [VSUB4S] = {0x6ea08400, THREE},
    [VMUL4S] = {0x4ea09c00, THREE}, [VAND16B]= {0x4e201c00, THREE},
    [VORR16B]= {0x4ea01c00, THREE}, [VEOR16B]= {0x6e201c00, THREE},
    [LDRQ] = {0x3dc00000, MEM}, [STRQ] = {0x3d800000, MEM},
};

static unsigned scale(enum Op op) {
    if (op == LDRB || op == STRB) return 1;
    return op == LDRQ || op == STRQ ? 16 : 8;
}

uint32_t encode(Insn i) {
    if ((unsigned)i.op >= OP_COUNT || (i.d | i.n | i.m) >= 32 || i.cond >= 16) return 0;
    enum Format f = ops[i.op].fmt;
    uint32_t w = ops[i.op].base, k = (uint32_t)i.k;
    if (i.shift && f != HALF) return 0;
    if (i.cond && f != SELECT && f != COND) return 0;
    if (i.m && f != THREE && f != COMPARE && f != SELECT) return 0;
    if (i.n && (f == HALF || f == ADDRESS || f == JUMP || f == COND || f == TRAP)) return 0;
    if (i.d && (f == COMPARE || f == TEST || f == JUMP || f == COND || f == LINK || f == TRAP)) return 0;
    switch (f) {
    case HALF:
        if (k > 65535 || i.shift > 48 || i.shift % 16) return 0;
        return w | (i.shift / 16 << 21) | (k << 5) | i.d;
    case THREE: case COMPARE: case SELECT: case LINK: case TRAP:
        return k ? 0 : w | i.d | (i.n << 5) | (i.m << 16) | (i.cond << 12);
    case IMM: case TEST: case MEM: {
        unsigned unit = f == MEM ? scale(i.op) : 1;
        if (k % unit || k / unit > 4095) return 0;
        return w | i.d | (i.n << 5) | ((k / unit) << 10);
    }
    case ADDRESS:
        if (i.k < -1048576 || i.k >= 1048576) return 0;
        return w | ((k & 3) << 29) | (((k >> 2) & 0x7ffff) << 5) | i.d;
    case JUMP: case COND: {
        int32_t limit = f == JUMP ? 134217728 : 1048576;
        if (i.k < -limit || i.k >= limit || k % 4) return 0;
        if (f == JUMP) return w | ((k >> 2) & 0x3ffffff);
        return w | (((k >> 2) & 0x7ffff) << 5) | i.cond;
    }
    }
    return 0;
}

static int32_t signed_field(uint32_t bits, unsigned width) {
    int32_t sign = 1 << (width-1);
    return (int32_t)(bits ^ (uint32_t)sign) - sign;
}

int decode(uint32_t w, Insn *out) {
    static const uint32_t fields[] = {
        [HALF]=0x7fffff, [THREE]=0x1f03ff, [COMPARE]=0x1f03e0,
        [SELECT]=0x1ff3ff, [IMM]=0x3fffff, [TEST]=0x3fffe0,
        [ADDRESS]=0x60ffffff, [MEM]=0x3fffff, [JUMP]=0x3ffffff,
        [COND]=0xffffef, [LINK]=0x3e0, [TRAP]=0
    };
    /* Prefer CMP/CMPI for SUBS/SUBSI with destination XZR. */
    for (int op = OP_COUNT-1; op >= 0; --op) {
        enum Format f = ops[op].fmt;
        if ((w & ~fields[f]) != ops[op].base) continue;
        Insn i = {.op = op};
        unsigned d = w & 31, n = (w >> 5) & 31, m = (w >> 16) & 31;
        switch (f) {
        case HALF: i.d = d; i.shift = ((w >> 21) & 3)*16; i.k = (w >> 5) & 65535; break;
        case SELECT: i.cond = (w >> 12) & 15; /* fall through */
        case THREE: i.d = d; /* fall through */
        case COMPARE: i.n = n; i.m = m; break;
        case MEM: case IMM: case TEST:
            i.d = f == TEST ? 0 : d;
            i.n = n;
            i.k = ((w >> 10) & 4095) * (f == MEM ? scale(i.op) : 1);
            break;
        case ADDRESS:
            i.d = d;
            i.k = signed_field(((w >> 29) & 3) | ((w >> 3) & 0x1ffffc), 21);
            break;
        case JUMP: i.k = 4*signed_field(w & 0x3ffffff, 26); break;
        case COND: i.k = 4*signed_field((w >> 5) & 0x7ffff, 19); i.cond = w & 15; break;
        case LINK: i.n = n; break;
        case TRAP: break;
        }
        *out = i;
        return 1;
    }
    return 0;
}

/* One RX PT_LOAD covering headers, text and optional constant data. */
size_t emit_elf(uint8_t *out, size_t cap, const Insn *text, size_t count,
                const uint8_t *rodata, size_t len) {
    if (!count || cap < HEADER || count > (cap-HEADER)/4 || len > cap-HEADER-4*count) return 0;
    size_t end = HEADER + 4*count + len;
    for (size_t j = 0; j < HEADER; ++j) out[j] = 0;
    put_le(out, 8, UINT64_C(0x10102464c457f));
    put_le(out+16, 2, 2);
    put_le(out+18, 2, 183);
    put_le(out+20, 4, 1);
    put_le(out+24, 8, BASE + HEADER);
    put_le(out+32, 8, 64);
    put_le(out+52, 2, 64);
    put_le(out+54, 2, 56);
    put_le(out+56, 2, 1);
    put_le(out+64, 4, 1);
    put_le(out+68, 4, 5);
    put_le(out+80, 8, BASE);
    put_le(out+88, 8, BASE);
    put_le(out+96, 8, end);
    put_le(out+104, 8, end);
    put_le(out+112, 8, 65536);
    for (size_t j = 0; j < count; ++j) {
        uint32_t w = encode(text[j]);
        if (!w) return 0;
        put_le(out+HEADER+4*j, 4, w);
    }
    for (size_t j = 0; j < len; ++j) out[end-len+j] = rodata[j];
    return end;
}
