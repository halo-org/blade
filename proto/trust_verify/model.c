#include "model.h"

enum { INVALID=255, COPY=256 };
static uint64_t little(const uint8_t *p, unsigned n) {
    uint64_t value = 0;
    for (unsigned i = 0; i < n; ++i) value |= (uint64_t)p[i] << (8*i);
    return value;
}

/* Check operand types, dominance and canonical unused fields. */
static int well_formed(const uint8_t *mir, size_t n) {
    if (n < 2 || mir[0] > MAX_OPS || n != 2u + OP_BYTES*mir[0] || mir[1] >= 4+mir[0]) return 0;
    for (unsigned i = 0; i < mir[0]; ++i) {
        const uint8_t *p = mir+2+OP_BYTES*i;
        uint64_t k = little(p+3,8);
        if (p[0] > NEGATE || p[1] >= i+4 || p[2] >= i+4) return 0;
        if (p[0] == CONSTANT) {
            if (p[1] || p[2]) return 0;
        } else if (p[0] == LEFT || p[0] == RIGHT) {
            if (k >= 64 || p[2]) return 0;
        } else if (k || (p[0] >= INVERT && p[2])) return 0;
    }
    return 1;
}

/* One inductive step of register simulation. Reject prefixes, memory
   operands or partial writes outside the model. Never trust a hint for
   instruction length: require the exact length of the decoded form. */
static int step(const uint8_t *p, unsigned len, uint8_t regs[16],
                const uint8_t *mir, unsigned id) {
    unsigned rex = 0;
    if (len && (*p & 0xf0) == 0x40) { rex = *p++; --len; }
    if (!len || (rex & 2)) return 0;
    unsigned byte = *p++, kind = INVALID, dst, a = 0, b = 0;
    --len;
    uint64_t k = 0;
    if ((byte & 0xf8) == 0xb8) {
        unsigned width = (rex & 8) ? 8 : 4;
        if (len != width || (rex & 4)) return 0;
        dst = (byte & 7) | ((rex & 1)<<3);
        kind = CONSTANT;
        k = little(p,width);
    } else {
        if (!(rex & 8) || !len) return 0;
        if (byte == 0x0f) {
            if (len < 2 || *p++ != 0xaf) return 0;
            --len;
        }
        unsigned m = *p++;
        --len;
        if (m < 0xc0) return 0;
        unsigned r = ((m>>3)&7) | ((rex&4)<<1), rm = (m&7) | ((rex&1)<<3);
        dst = rm;
        if (byte == 0xc7) {
            if (r || len != 4) return 0;
            k = little(p,4);
            if (k >> 31) k |= UINT64_MAX << 32;
            kind = CONSTANT;
        } else if (byte == 0xc1 || byte == 0xd1) {
            if ((r != 4 && r != 5) || len != (byte == 0xc1)) return 0;
            kind = r == 4 ? LEFT : RIGHT;
            a = regs[rm];
            k = len ? *p & 63 : 1;
        } else if (byte == 0xf7) {
            if ((r != 2 && r != 3) || len) return 0;
            kind = r == 2 ? INVERT : NEGATE;
            a = regs[rm];
        } else {
            if (len) return 0;
            int reverse = byte & 2;
            dst = reverse ? r : rm;
            a = regs[dst];
            b = regs[reverse ? rm : r];
            switch (byte) {
            case 0x89: case 0x8b: kind = COPY; break;
            case 0x01: case 0x03: kind = PLUS; break;
            case 0x29: case 0x2b: kind = MINUS; break;
            case 0x0f: kind = TIMES; break;
            case 0x21: case 0x23: kind = BIT_AND; break;
            case 0x09: case 0x0b: kind = BIT_OR; break;
            case 0x31: case 0x33: kind = BIT_XOR; break;
            default: return 0;
            }
        }
    }
    /* RBX, RSP, RBP and R12..R15 must be preserved. */
    if ((dst >= 3 && dst <= 5) || dst >= 12 || id >= 4u+mir[0]) return 0;
    if (kind == COPY) {
        if (b != id) return 0;
    } else {
        if (id < 4) return 0;
        const uint8_t *op = mir+2+(id-4)*OP_BYTES;
        if (op[0] != kind || little(op+3,8) != k) return 0;
        int commutes = kind == PLUS || kind == TIMES || kind == BIT_AND ||
                       kind == BIT_OR || kind == BIT_XOR;
        if ((a != op[1] || b != op[2]) && !(commutes && a == op[2] && b == op[1])) return 0;
    }
    regs[dst] = id;
    return 1;
}

int replay(const uint8_t *code, size_t size, const uint8_t *mir, size_t n,
           const uint8_t *proof, size_t length) {
    if (!well_formed(mir,n) || length < 4 || length != 2 + 2*little(proof,2)) return 0;
    uint8_t regs[16], seen[MAX_OPS+4] = {0};
    for (int j = 0; j < 16; ++j) regs[j] = INVALID;
    regs[7]=0; regs[6]=1; regs[2]=2; regs[1]=3;
    for (size_t i = 2; i < length; i += 2) {
        unsigned bytes = proof[i], id = proof[i+1];
        if (!bytes || bytes > size) return 0;
        if (i+2 == length) {
            if (bytes != 1 || size != 1 || *code != 0xc3 || id != mir[1] || regs[0] != id) return 0;
            for (unsigned j = 4; j < 4u+mir[0]; ++j) if (!seen[j]) return 0;
            return 1;
        }
        if (!step(code,bytes,regs,mir,id)) return 0;
        seen[id] = 1;
        code += bytes;
        size -= bytes;
    }
    return 0;
}
