#include "x86.h"

#include <stdlib.h>
#include <string.h>

/* Little-endian x86-64 target. All scalar arithmetic is unsigned, modulo 2^w.
   The decoder is side-effect free and only fetches bytes of this instruction. */
typedef uint64_t U;
typedef __uint128_t Wide;
typedef struct {
    enum { REG, HIGH, MEM, REL, IMM } kind;
    U value;
} Arg;

typedef struct {
    X86 *x;
    const uint8_t *fetch;
    unsigned available, length;
    Arg dst, src;
    U extra;
    enum X86Result fault;
    enum X86Op op;
    uint16_t modrm, sib;
    uint8_t rex, prefix, vex, vvvv, vector_bytes;
    uint8_t bits, src_bits, cc, factors, tuple, mask, reverse;
} Decode;

static U mask(unsigned w) { return UINT64_MAX >> (64 - w); }
static U top(unsigned w) { return UINT64_C(1) << (w - 1); }
static U sx(U v, unsigned w) { return (v ^ top(w)) - top(w); }
static Arg imm(U v) { return (Arg){IMM, v}; }
static Arg reg(unsigned r) { return (Arg){REG, r}; }

/* Operand reads have four possible sizes. Constant copies also handle
   unaligned bytes without a host alignment assumption. */
static U little(const uint8_t *p, unsigned bytes)
{
    switch (bytes) {
    case 1: return *p;
    case 2: { uint16_t v; memcpy(&v, p, sizeof v); return v; }
    case 4: { uint32_t v; memcpy(&v, p, sizeof v); return v; }
    case 8: { uint64_t v; memcpy(&v, p, sizeof v); return v; }
    default: abort();
    }
}

static U take(Decode *d, unsigned count)
{
    if (d->fault) return 0;
    if (d->length + count > 15) { d->fault = INVALID; return 0; }
    const uint8_t *p = d->length + count <= d->available
                     ? d->fetch + d->length
                     : !d->x ? NULL : x86_ptr(d->x, d->x->cpu.rip + d->length, count, EXEC);
    if (!p) { d->fault = PAGE_FAULT; return 0; }
    d->length += count;
    return little(p, count);
}

static unsigned byte(Decode *d)
{
    if (d->length < 15 && d->length < d->available && !d->fault)
        return d->fetch[d->length++];
    return take(d, 1);
}
static U take_signed(Decode *d, unsigned n) { return sx(take(d, n), 8 * n); }
static U literal(Decode *d, unsigned w)
{
    return w == 64 ? take_signed(d, 4) : take(d, w / 8);
}

static Arg field(Decode *d, unsigned code, unsigned bits)
{
    if (!d->rex && bits == 8 && code >= 4) return (Arg){HIGH, code - 4};
    return reg(code);
}

static Arg rfield(Decode *d, unsigned m)
{
    return field(d, ((m >> 3) & 7) | ((d->rex & 4) << 1), d->bits);
}

static Arg rm(Decode *d, unsigned m, unsigned bits)
{
    d->modrm = m + 1;
    unsigned mod = m >> 6, base = m & 7;
    unsigned ext = (d->rex & 1) << 3;
    if (mod == 3) return field(d, base | ext, bits);
    if (!mod && base == 5) return (Arg){REL, take_signed(d, 4)};
    static const U zero[16];
    const U *r = d->x ? d->x->cpu.gpr : zero;
    U a = 0;
    if (base == 4) {
        unsigned sib = byte(d), index = ((sib >> 3) & 7) | ((d->rex & 2) << 2);
        d->sib = sib + 1;
        if (index != RSP) a = r[index] << (sib >> 6);
        base = sib & 7;
        if (!mod && base == 5) return (Arg){MEM, a + take_signed(d, 4)};
    }
    base |= ext;
    a += r[base];
    if (base == RSP && d->op == POP && d->x) a += bits / 8;
    if (mod == 1) a += take_signed(d, 1) * d->tuple;
    if (mod == 2) a += take_signed(d, 4);
    return (Arg){MEM, a};
}

static int pair(Decode *d, enum X86Op op, int reverse)
{
    d->op = op;
    unsigned m = byte(d);
    Arg a = rfield(d, m), b = rm(d, m, d->src_bits ? d->src_bits : d->bits);
    d->dst = reverse ? b : a;
    d->src = reverse ? a : b;
    return op != LEA || (m >> 6) != 3;
}

/* VEX mask operations in the partition loop use the L bit for operand
   count. KMOVW to/from a GPR always transfers a zero-extended word. */
static int mask_word(Decode *d, unsigned code)
{
    if (d->prefix || (d->rex & 8) || d->vvvv > 7) return 0;
    if (code == 0x47) {
        if (d->vector_bytes != 32) return 0;
    } else if (d->vector_bytes != 16 || d->vvvv) return 0;
    pair(d, code == 0x47 ? KXORW : code == 0x44 ? KNOTW : KMOVW, 0);
    d->reverse = code == 0x93;
    return d->src.kind == REG && (d->reverse || d->dst.value < 8) &&
           (code == 0x92 || d->src.value < 8);
}

/* Only the compiler's EVEX.512.W1 forms. Reject extended registers above
   15, embedded rounding, zeroing and reserved fields rather than aliasing
   them to a different instruction. Only mod=01 uses tuple-scaled disp8. */
static int partition(Decode *d)
{
    unsigned a = byte(d);
    unsigned b = byte(d);
    unsigned c = byte(d);
    unsigned code = byte(d);
    if ((a & 0x1c) != 0x10 || (b & 0x84) != 0x84 || (c & 0xf8) != 0x48) return 0;
    d->rex = 0x48 | ((~a >> 5) & 7);
    d->vvvv = (~b >> 3) & 15;
    d->mask = c & 7;
    if ((a & 3) == 3 && (b & 3) == 1 && code == 0x1e) {
        pair(d, VPCMPUQ, 0);
        return !(d->rex & 2) && d->src.kind == REG && d->dst.value < 8 && byte(d) == 1;
    }
    if (d->vvvv) return 0;
    if ((a & 3) == 2 && (b & 3) == 1 && code == 0x8b) {
        d->tuple = 8;
        pair(d, VPCOMPRESSQ, 1);
        return d->dst.kind != REG;
    }
    if (d->mask) return 0;
    if ((a & 3) == 1 && (b & 3) == 2 && code == 0x6f) {
        d->tuple = 64;
        pair(d, VMOVDQU64, 0);
    } else if ((a & 3) == 2 && (b & 3) == 1 && code == 0x59) {
        d->tuple = 8;
        pair(d, VPBROADCASTQ, 0);
    } else return 0;
    return d->src.kind != REG;
}

static int vector(Decode *d, unsigned code)
{
    int vex = d->vex;
    enum X86Op op;
    if (vex && (code == 0x44 || code == 0x47 || code == 0x92 || code == 0x93))
        return mask_word(d, code);
    if (code == 0x10 || code == 0x11)
        return !d->prefix && !d->vvvv && pair(d, vex ? VMOVUPS : MOVUPS, code == 0x11);
    if (code == 0x50 && !vex && !d->prefix) {
        pair(d, MOVMSKPS, 0);
        return d->src.kind == REG;
    }
    if (code == 0x77 && vex) {
        d->op = VZEROUPPER;
        return !d->prefix && !d->vvvv && d->vector_bytes == 16;
    }
    if (code == 0x6f || code == 0x7f) {
        if (d->prefix != 2 || d->vvvv) return 0;
        op = vex ? VMOVDQU : MOVDQU;
    } else if (code == 0x58 || code == 0x59) {
        if (d->prefix) return 0;
        op = code == 0x58 ? (vex ? VADDPS : ADDPS) : (vex ? VMULPS : MULPS);
    } else {
        if (d->prefix != 1) return 0;
        switch (code) {
        case 0x6e: case 0x7e: /* MOVD to/from r/m32, not MOVQ. */
            if (d->vvvv || d->vector_bytes != 16 || (d->rex & 8)) return 0;
            d->bits = 32;
            d->reverse = code == 0x7e;
            return pair(d, vex ? VMOVD : MOVD, d->reverse);
        case 0x66: case 0x76:
            return !vex && pair(d, code == 0x66 ? PCMPGTD : PCMPEQD, 0);
        case 0x71: case 0x72: {
            unsigned m = byte(d);
            if ((m & 0xf8) != 0xd0 || (vex ? code != 0x71 : code != 0x72)) return 0;
            d->op = vex ? VPSRLW : PSRLD;
            d->src = rm(d, m, 128);
            d->dst = vex ? reg(d->vvvv) : d->src;
            d->extra = byte(d);
            return 1;
        }
        case 0x70:
            if (d->vvvv) return 0;
            pair(d, vex ? VPSHUFD : PSHUFD, 0);
            d->extra = byte(d);
            return 1;
        case 0xf5: op = vex ? VPMADDWD : PMADDWD; break;
        case 0xfa: op = vex ? VPSUBD : PSUBD; break;
        case 0xfe: op = vex ? VPADDD : PADDD; break;
        case 0xd4: op = vex ? VPADDQ : PADDQ; break;
        case 0xef: op = vex ? VPXOR : PXOR; break;
        case 0xdb: op = vex ? VPAND : PAND; break;
        case 0xeb: op = vex ? VPOR : POR; break;
        case 0x74: op = vex ? VPCMPEQB : PCMPEQB; break;
        case 0xd7: op = vex ? VPMOVMSKB : PMOVMSKB; break;
        default: return 0;
        }
    }
    pair(d, op, code == 0x7f);
    return (code != 0xd7) || (d->src.kind == REG && !d->vvvv);
}

static int extended(Decode *d, unsigned code)
{
    d->cc = code & 15;
    if ((code & 0xf8) == 0xc8 && d->bits != 16) {
        d->op = BSWAP;
        d->dst = reg((code & 7) | ((d->rex & 1) << 3));
        return 1;
    }
    if ((code >> 4) == 4) return pair(d, CMOVCC, 0);
    if ((code >> 4) == 8) {
        d->op = JCC;
        d->src = (Arg){REL, take_signed(d, 4)};
        return 1;
    }
    if ((code >> 4) == 9) {
        d->op = SETCC;
        d->bits = 8;
        d->dst = rm(d, byte(d), 8);
        return 1;
    }
    switch (code) {
    case 0x05: d->op = SYSCALL; return 1;
    case 0xa2: d->op = CPUID; return d->length == 2;
    case 0x01:
        if (d->length != 2 || byte(d) != 0xd0) return 0;
        d->modrm = 0xd0 + 1;
        d->op = XGETBV;
        return 1;
    case 0xba: {
        unsigned m = byte(d);
        if (((m >> 3) & 7) != 5) return 0;
        d->op = BTS;
        d->dst = rm(d, m, d->bits);
        d->src = imm(byte(d));
        return 1;
    }
    case 0x2a:
        return d->prefix == 2 && pair(d, CVTSI2SS, 0);
    case 0x58: case 0x5e:
        if (d->prefix == 2) return pair(d, code == 0x58 ? ADDSS : DIVSS, 0);
        return vector(d, code);
    case 0x6f:
        if (d->prefix == 1) return pair(d, MOVDQA, 0);
        return vector(d, code);
    case 0x38: {
        unsigned op = byte(d);
        if (op == 0x00) return d->prefix == 1 && pair(d, PSHUFB, 0);
        if (d->prefix || op < 0xcb || op > 0xcd) return 0;
        return pair(d, op == 0xcb ? SHA256RNDS2 : op == 0xcc ? SHA256MSG1 : SHA256MSG2, 0);
    }
    case 0x3a: {
        unsigned op = byte(d);
        if (d->prefix != 1 || (op != 14 && op != 15)) return 0;
        pair(d, op == 14 ? PBLENDW : PALIGNR, 0);
        d->extra = byte(d);
        return 1;
    }
    case 0xa3:
        /* Register bit strings wrap the offset. Memory BT would also
           change the effective address and is outside this subset. */
        pair(d, BT, 1);
        return d->dst.kind == REG;
    case 0xb8: return d->prefix == 2 && pair(d, POPCNT, 0);
    case 0xbc: return d->prefix != 2 && pair(d, BSF, 0);
    case 0xaf: d->factors = 2; return pair(d, IMUL, 0);
    case 0xb6: case 0xb7: case 0xbe: case 0xbf:
        d->src_bits = code & 1 ? 16 : 8;
        return pair(d, code & 8 ? MOVSX : MOVZX, 0);
    default: return vector(d, code);
    }
}

static int decode(Decode *d)
{
    unsigned code;
    d->tuple = 1;
    d->vector_bytes = 16;
    for (;;) {
        code = byte(d);
        if (code == 0x66 || code == 0xf3) {
            d->prefix = code == 0x66 ? 1 : 2;
            d->rex = 0;
        } else if ((code & 0xf0) == 0x40) d->rex = code;
        else break;
    }
    unsigned stack = d->prefix == 1 ? 16 : 64;
    unsigned w = d->bits = d->rex & 8 ? 64 : d->prefix == 1 ? 16 : 32;
    unsigned r = (code & 7) | ((d->rex & 1) << 3);
    if (code == 0x0f) return extended(d, byte(d));
    if (code == 0x62) return !d->prefix && !d->rex && partition(d);
    if (code == 0xc5 || code == 0xc4) {
        if (d->prefix || d->rex) return 0;
        unsigned v = byte(d), map = 1;
        d->vex = 1;
        if (code == 0xc4) {
            map = v & 31;
            d->rex = 0x40 | ((~v >> 5) & 7);
            v = byte(d);
            d->rex |= (v >> 4) & 8;
        } else d->rex = 0x40 | ((~v >> 5) & 4);
        d->vvvv = (~v >> 3) & 15;
        d->vector_bytes = (v & 4) ? 32 : 16;
        d->prefix = v & 3;
        unsigned op = byte(d);
        if (map == 1) return vector(d, op);
        if (map == 2 && op == 0xf7 && d->prefix && d->vector_bytes == 16) {
            d->bits = d->rex & 8 ? 64 : 32;
            return pair(d, d->prefix == 1 ? SHLX : d->prefix == 2 ? SARX : SHRX, 0);
        }
        if (d->prefix != 1) return 0;
        if (map == 2 && op == 0x00) return pair(d, VPSHUFB, 0);
        if (map == 2 && op == 0x5a && d->vector_bytes == 32 && !d->vvvv && !(v & 128)) {
            pair(d, VBROADCASTI128, 0);
            return d->src.kind != REG;
        }
        if (map == 2 && op == 0x40) return pair(d, VPMULLD, 0);
        if (map == 3 && op == 0x39 && d->vector_bytes == 32 && !d->vvvv && !(v & 128)) {
            pair(d, VEXTRACTI128, 1);
            d->extra = byte(d) & 1;
            return 1;
        }
        return 0;
    }
    if (code < 0x40 && (code & 7) <= 5) {
        if (!(code & 1)) d->bits = 8;
        d->op = ADD + (code >> 3);
        if (code & 4) {
            d->dst = reg(RAX);
            d->src = imm(literal(d, d->bits));
            return 1;
        }
        return pair(d, d->op, !(code & 2));
    }
    if ((code >> 4) == 5) {
        d->op = code & 8 ? POP : PUSH;
        d->bits = stack;
        d->dst = reg(r);
        return 1;
    }
    if ((code >> 4) == 7) {
        d->op = JCC;
        d->cc = code & 15;
        d->src = (Arg){REL, take_signed(d, 1)};
        return 1;
    }
    if ((code >> 4) == 11) {
        d->op = MOV;
        if (!(code & 8)) d->bits = 8;
        d->dst = field(d, r, d->bits);
        d->src = imm(take(d, d->bits / 8));
        return 1;
    }
    unsigned m, group;
    switch (code) {
    case 0xf9: d->op = STC; return d->length == 1;
    case 0xf2:
        d->op = SCASB;
        d->bits = 8;
        return d->length == 1 && byte(d) == 0xae;
    case 0xac:
        d->op = LODSB;
        d->bits = 8;
        return d->length == 1;
    case 0xa4: case 0xaa:
        d->op = code == 0xa4 ? MOVSB : STOSB;
        d->bits = 8;
        return (d->prefix == 2 && d->length == 2) || d->length == 1;
    case 0xa5: case 0xab:
        d->op = code == 0xa5 ? MOVSQ : STOSQ;
        return d->rex == 0x48 && (d->length == 2 || (d->prefix == 2 && d->length == 3));
    case 0xa6: case 0xa7:
        /* Only the two exact REPE forms used by the bootstrap. */
        d->op = CMPS;
        if (d->prefix != 2) return 0;
        if (code == 0xa6) {
            d->bits = 8;
            return d->length == 2;
        }
        return d->length == 3 && d->rex == 0x48;
    case 0x63:
        d->src_bits = w == 64 ? 32 : w;
        return pair(d, MOVSX, 0);
    case 0x68: case 0x6a:
        d->op = PUSH;
        d->bits = stack;
        d->dst = imm(code == 0x68 ? literal(d, stack) : take_signed(d, 1));
        return 1;
    case 0x69: case 0x6b:
        d->factors = 3;
        pair(d, IMUL, 0);
        d->extra = code == 0x69 ? literal(d, w) : take_signed(d, 1);
        return 1;
    case 0x80: case 0x81: case 0x83:
        if (code == 0x80) d->bits = 8;
        m = byte(d);
        d->op = ADD + ((m >> 3) & 7);
        d->dst = rm(d, m, d->bits);
        d->src = imm(code == 0x83 ? take_signed(d, 1) : literal(d, d->bits));
        return 1;
    case 0x84: case 0x85: case 0x88: case 0x89: case 0x8a: case 0x8b:
        if (!(code & 1)) d->bits = 8;
        return pair(d, code & 8 ? MOV : TEST, !(code & 2));
    case 0x8d: return pair(d, LEA, 0);
    case 0x8f: case 0xfe: case 0xff:
        m = byte(d);
        group = (m >> 3) & 7;
        if (code != 0x8f && group <= 1) {
            d->op = group ? DEC : INC;
            if (code == 0xfe) d->bits = 8;
            d->dst = rm(d, m, d->bits);
            return 1;
        }
        if (code == 0x8f && !group) d->op = POP;
        else if (code == 0xff && group == 6) d->op = PUSH;
        else if (code == 0xff && group == 2) d->op = CALL;
        else if (code == 0xff && group == 4) d->op = JMP;
        else return 0;
        if (d->op == CALL || d->op == JMP) {
            d->bits = 64;
            d->src = rm(d, m, 64);
        } else {
            d->bits = stack;
            d->dst = rm(d, m, stack);
        }
        return 1;
    case 0x90:
        if (!(d->rex & 1)) { d->op = NOP; return 1; }
        /* fall through */
    case 0x91: case 0x92: case 0x93: case 0x94: case 0x95: case 0x96: case 0x97:
        d->op = XCHG;
        d->dst = reg(RAX);
        d->src = reg(r);
        return 1;
    case 0x99:
        d->op = CDQ;
        d->src = reg(RAX);
        d->dst = reg(RDX);
        return 1;
    case 0xa8: case 0xa9:
        d->op = TEST;
        if (!(code & 1)) d->bits = 8;
        d->dst = reg(RAX);
        d->src = imm(literal(d, d->bits));
        return 1;
    case 0xc0: case 0xc1: case 0xd0: case 0xd1: case 0xd2: case 0xd3:
        if (!(code & 1)) d->bits = 8;
        m = byte(d);
        switch ((m >> 3) & 7) {
        case 0: d->op = ROL; break;
        case 1: d->op = ROR; break;
        case 4: d->op = SHL; break;
        case 5: d->op = SHR; break;
        case 7: d->op = SAR; break;
        default: return 0;
        }
        d->dst = rm(d, m, d->bits);
        d->src = code < 0xd0 ? imm(byte(d)) : (code & 2 ? reg(RCX) : imm(1));
        return 1;
    case 0xc9:
        d->op = LEAVE;
        d->bits = stack;
        d->src = (Arg){MEM, d->x ? d->x->cpu.gpr[RBP] : 0};
        d->dst = reg(RBP);
        return 1;
    case 0xc2: case 0xc3:
        d->op = RET;
        d->bits = stack;
        if (code == 0xc2) d->extra = take(d, 2);
        return 1;
    case 0xc6: case 0xc7:
        d->op = MOV;
        if (code == 0xc6) d->bits = 8;
        m = byte(d);
        if (m & 56) return 0;
        d->dst = rm(d, m, d->bits);
        d->src = imm(literal(d, d->bits));
        return 1;
    case 0xe8: case 0xe9: case 0xeb:
        d->op = code == 0xe8 ? CALL : JMP;
        d->src = (Arg){REL, take_signed(d, code == 0xeb ? 1 : 4)};
        d->bits = 64;
        return 1;
    case 0xf6: case 0xf7:
        if (code == 0xf6) d->bits = 8;
        m = byte(d);
        group = (m >> 3) & 7;
        if (group == 1) return 0;
        d->op = group ? NOT + group - 2 : TEST;
        d->dst = rm(d, m, d->bits);
        if (!group) d->src = imm(literal(d, d->bits));
        else if (group >= 4) d->factors = 1;
        return 1;
    default: return 0;
    }
}

enum X86Result x86_decode(const uint8_t *p, unsigned n, Instruction *result)
{
    Decode d = { .fetch = p, .available = n };
    int valid = decode(&d);
    if (d.fault) return d.fault;
    if (!valid) return INVALID;
    int rel = d.src.kind == REL && (d.op == JMP || d.op == JCC || d.op == CALL);
    U disp = 0;
    if (d.src.kind == MEM || d.src.kind == REL) disp = d.src.value;
    if (d.dst.kind == MEM || d.dst.kind == REL) disp = d.dst.value;
    *result = (Instruction){ d.op, d.length, d.bits, d.cc, d.modrm, d.sib, d.rex, rel, disp };
    return STEP;
}

static U load(X86 *x, Arg a, unsigned w)
{
    U v = 0;
    switch (a.kind) {
    case REG: v = x->cpu.gpr[a.value]; break;
    case HIGH: v = x->cpu.gpr[a.value] >> 8; break;
    case MEM: return little(x->memory + (a.value - x->base), w / 8);
    default: v = a.value; break;
    }
    return v & mask(w);
}

static void store(X86 *x, Arg a, unsigned w, U value)
{
    value &= mask(w);
    if (a.kind == MEM) {
        memcpy(x->memory + (a.value - x->base), &value, w / 8);
    } else {
        U *r = x->cpu.gpr + a.value;
        if (a.kind == HIGH) *r = (*r & ~UINT64_C(0xff00)) | (value << 8);
        else if (w >= 32) *r = value;
        else *r = (*r & ~mask(w)) | value;
    }
}

static unsigned szp(U value, unsigned w)
{
    unsigned parity = (0x9669 >> ((value ^ (value >> 4)) & 15)) & 1;
    return (parity ? PF : 0) | (!value ? ZF : 0) | (value & top(w) ? SF : 0);
}

static void update_flags(X86 *x, unsigned changed, unsigned value, unsigned undefined)
{
    x->cpu.rflags = (x->cpu.rflags & ~(U)changed) | value;
    x->defined = (x->defined | changed) & ~undefined;
}

static int condition(unsigned cc, U flags)
{
    int c = !!(flags & CF), z = !!(flags & ZF), s = !!(flags & SF);
    int o = !!(flags & OF), p = !!(flags & PF);
    int test[] = { o, c, z, c || z, s, p, s != o, z || (s != o) };
    return test[cc >> 1] ^ (cc & 1);
}

static U arithmetic(X86 *x, enum X86Op op, U a, U b, unsigned w)
{
    int sub = op == SUB || op == SBB || op == CMP;
    U carry = (op == ADC || op == SBB) && (x->cpu.rflags & CF);
    U z = (sub ? a - b - carry : a + b + carry) & mask(w);
    int cf = sub ? a < b || (carry && a == b) : z < a || (carry && z == a);
    U overflow = (a ^ z) & (sub ? a ^ b : ~(a ^ b)) & top(w);
    unsigned f = szp(z, w) | ((a ^ b ^ z) & AF) | (cf ? CF : 0) | (overflow ? OF : 0);
    update_flags(x, STATUS, f, 0);
    return z;
}

static U shift(X86 *x, enum X86Op op, U a, U count, unsigned w)
{
    unsigned n = count & (w == 64 ? 63 : 31);
    if (!n) return a;
    U z;
    unsigned c, o, undefined = n == 1 ? 0 : OF;
    if (op == ROL || op == ROR) {
        unsigned left = (op == ROL ? n : w - n) % w;
        z = left ? ((a << left) | (a >> (w - left))) & mask(w) : a;
        c = op == ROL ? z & 1 : z >> (w - 1);
        o = op == ROL ? c ^ (z >> (w - 1)) : c ^ ((z >> (w - 2)) & 1);
        update_flags(x, CF | OF, c | (o ? OF : 0), undefined);
    } else {
        if (op == SHL) {
            z = (a << n) & mask(w);
            c = n <= w ? (a >> (w - n)) & 1 : 0;
            o = (z >> (w - 1)) ^ c;
        } else {
            U ext = op == SAR ? sx(a, w) : a;
            c = (ext >> (n - 1)) & 1;
            z = ext >> n;
            if (op == SAR && (a & top(w))) z |= UINT64_MAX << (64 - n);
            z &= mask(w);
            o = op == SHR && (a & top(w));
        }
        if (n >= w && op != SAR) undefined |= CF;
        update_flags(x, STATUS, szp(z, w) | c | (o ? OF : 0), undefined | AF);
    }
    return z;
}

static void multiply(Decode *d, U a, U b)
{
    X86 *x = d->x;
    unsigned w = d->bits;
    if (d->factors == 1) b = load(x, reg(RAX), w);
    if (d->factors == 3) a = d->extra & mask(w);
    int na = d->op == IMUL && (a & top(w));
    int nb = d->op == IMUL && (b & top(w));
    Wide p = (Wide)(na ? -a & mask(w) : a) * (nb ? -b & mask(w) : b);
    if (na != nb) p = -p;
    U low = p & mask(w), high = (p >> w) & mask(w);
    int overflow = high != (d->op == IMUL && (low & top(w)) ? mask(w) : 0);
    update_flags(x, STATUS, overflow ? CF | OF : 0, STATUS & ~(CF | OF));
    if (d->factors != 1) store(x, d->dst, w, low);
    else if (w == 8) store(x, reg(RAX), 16, p);
    else {
        store(x, reg(RAX), w, low);
        store(x, reg(RDX), w, high);
    }
}

/* Magnitude division avoids both signed overflow and C's MIN / -1 trap. */
static enum X86Result divide(Decode *d, U b)
{
    if (!b) return DIVIDE_ERROR;
    X86 *x = d->x;
    unsigned w = d->bits;
    Wide a = w == 8 ? load(x, reg(RAX), 16) :
             ((Wide)load(x, reg(RDX), w) << w) | load(x, reg(RAX), w);
    int na = d->op == IDIV && (a >> (2 * w - 1));
    int nb = d->op == IDIV && (b & top(w));
    if (na) a = -a & (~(Wide)0 >> (128 - 2 * w));
    if (nb) b = -b & mask(w);
    Wide q = a / b;
    if (q > (d->op == IDIV ? top(w) - (na == nb) : mask(w))) return DIVIDE_ERROR;
    U rem = a % b;
    if (na) rem = -rem;
    store(x, reg(RAX), w, na == nb ? q : -q);
    store(x, w == 8 ? (Arg){HIGH, RAX} : reg(RDX), w, rem);
    x->defined = 0;
    return STEP;
}

static U lane(const Cpu *cpu, unsigned z, unsigned i)
{
    return i < 4 ? cpu->ymm[z].q[i] : cpu->upper[z].q[i - 4];
}

static enum X86Result split(Decode *d)
{
    Cpu *cpu = &d->x->cpu;
    U a = d->dst.value, b = d->src.value;
    unsigned active = d->mask ? cpu->k[d->mask] : 255;
    switch (d->op) {
    case KMOVW:
        if (d->reverse) cpu->gpr[a] = cpu->k[b];
        else cpu->k[a] = cpu->gpr[b];
        break;
    case KNOTW: cpu->k[a] = ~cpu->k[b]; break;
    case KXORW: cpu->k[a] = cpu->k[d->vvvv] ^ cpu->k[b]; break;
    case VMOVDQU64: case VPBROADCASTQ: {
        const uint8_t *p = x86_ptr(d->x, b, d->tuple, READ);
        if (!p) return PAGE_FAULT;
        if (d->op == VMOVDQU64) {
            memcpy(cpu->ymm[a].b, p, 32);
            memcpy(cpu->upper[a].b, p + 32, 32);
        } else {
            U q;
            memcpy(&q, p, 8);
            for (unsigned i = 0; i < 4; ++i) cpu->ymm[a].q[i] = cpu->upper[a].q[i] = q;
        }
        break;
    }
    case VPCMPUQ:
        cpu->k[a] = 0;
        for (unsigned i = 0; i < 8; ++i)
            if ((active & (1u << i)) && lane(cpu, d->vvvv, i) < lane(cpu, b, i))
                cpu->k[a] |= 1u << i;
        break;
    case VPCOMPRESSQ: {
        /* Only selected lanes touch memory, packed in increasing order.
           In particular a zero mask needs no accessible destination. */
        U packed[8];
        unsigned n = 0;
        for (unsigned i = 0; i < 8; ++i)
            if (active & (1u << i)) packed[n++] = lane(cpu, b, i);
        if (n) {
            void *p = x86_ptr(d->x, a, n * 8, WRITE);
            if (!p) return PAGE_FAULT;
            memcpy(p, packed, n * 8);
        }
        break;
    }
    default: return INVALID;
    }
    return STEP;
}

static uint32_t rotate(uint32_t v, unsigned n)
{
    return (v >> n) | (v << (32 - n));
}

/* SHA-NI instruction semantics. Register lanes are numbered low to high.
   RNDS2 reads both old operands and implicit XMM0 before writing back. */
static Vector sha_op(enum X86Op op, Vector dst, Vector src, Vector implicit)
{
    if (op == SHA256MSG1 || op == SHA256MSG2) {
        for (unsigned i = 0; i < 4; ++i) {
            if (op == SHA256MSG1) {
                uint32_t w = i == 3 ? src.d[0] : dst.d[i + 1];
                dst.d[i] += rotate(w, 7) ^ rotate(w, 18) ^ (w >> 3);
            } else {
                uint32_t w = i < 2 ? src.d[i + 2] : dst.d[i - 2];
                dst.d[i] += rotate(w, 17) ^ rotate(w, 19) ^ (w >> 10);
            }
        }
        return dst;
    }
    uint32_t a = src.d[3], b = src.d[2], c = dst.d[3], d = dst.d[2];
    uint32_t e = src.d[1], f = src.d[0], g = dst.d[1], h = dst.d[0];
    for (unsigned i = 0; i < 2; ++i) {
        uint32_t t = (rotate(e, 6) ^ rotate(e, 11) ^ rotate(e, 25)) +
                     (g ^ (e & (f ^ g))) + h + implicit.d[i];
        uint32_t u = (rotate(a, 2) ^ rotate(a, 13) ^ rotate(a, 22)) +
                     ((a & b) | ((a | b) & c));
        h = g; g = f; f = e; e = d + t;
        d = c; c = b; b = a; a = t + u;
    }
    return (Vector){ .d = {f, e, b, a} };
}

static enum X86Result simd(Decode *d)
{
    X86 *x = d->x;
    Cpu *cpu = &x->cpu;
    unsigned n = d->vector_bytes;
    if (d->op >= KMOVW) return split(d);
    if (d->op == VZEROUPPER) {
        memset(cpu->upper, 0, sizeof cpu->upper);
        for (unsigned i = 0; i < 16; ++i) memset(cpu->ymm[i].b + 16, 0, 16);
        return STEP;
    }
    if (d->op == ADDSS || d->op == DIVSS || d->op == CVTSI2SS) {
        if ((cpu->mxcsr & ~63u) != 0x1f80) return UNSUPPORTED;
        int convert = d->op == CVTSI2SS;
        unsigned bits = convert ? d->bits : 32;
        if (d->src.kind == MEM && !x86_ptr(x, d->src.value, bits / 8, READ)) return PAGE_FAULT;
        uint32_t *lane0 = &cpu->ymm[d->dst.value].d[0];
        if (convert) {
            *lane0 = signed_to_float(sx(load(x, d->src, bits), bits), &cpu->mxcsr);
        } else {
            uint32_t b = d->src.kind == MEM ? load(x, d->src, 32) : cpu->ymm[d->src.value].d[0];
            *lane0 = d->op == ADDSS ? binary32(*lane0, b, 0, &cpu->mxcsr)
                                   : div32(*lane0, b, &cpu->mxcsr);
        }
        return STEP;
    }
    int movd = d->op == MOVD || d->op == VMOVD;
    if (movd && d->reverse) {
        if (d->dst.kind == MEM && !x86_ptr(x, d->dst.value, 4, WRITE)) return PAGE_FAULT;
        store(x, d->dst, 32, cpu->ymm[d->src.value].d[0]);
        return STEP;
    }
    Vector right = {0};
    if (movd) {
        if (d->src.kind == MEM && !x86_ptr(x, d->src.value, 4, READ)) return PAGE_FAULT;
        right.d[0] = load(x, d->src, 32);
    } else if (d->src.kind == MEM) {
        if (!d->vex && d->op != MOVDQU && d->op != MOVUPS && d->src.value % 16)
            return GENERAL_PROTECTION;
        unsigned bytes = d->op == VBROADCASTI128 ? 16 : n;
        void *p = x86_ptr(x, d->src.value, bytes, READ);
        if (!p) return PAGE_FAULT;
        memcpy(right.b, p, bytes);
    } else if (d->op == VEXTRACTI128) {
        n = 16;
        memcpy(right.b, cpu->ymm[d->src.value].b + n * d->extra, n);
    } else right = cpu->ymm[d->src.value];
    if (d->dst.kind == MEM) {
        void *p = x86_ptr(x, d->dst.value, n, WRITE);
        if (!p) return PAGE_FAULT;
        memcpy(p, right.b, n);
        return STEP;
    }
    unsigned dest = d->dst.value;
    Vector left = cpu->ymm[d->vex ? d->vvvv : dest], out = {0};
    switch (d->op) {
    case PMOVMSKB: case VPMOVMSKB:
        cpu->gpr[dest] = 0;
        for (unsigned i = 0; i < n; ++i) cpu->gpr[dest] |= (U)(right.b[i] >> 7) << i;
        return STEP;
    case MOVMSKPS:
        cpu->gpr[dest] = 0;
        for (unsigned i = 0; i < 4; ++i) cpu->gpr[dest] |= (right.d[i] >> 31) << i;
        return STEP;
    case MOVD: case VMOVD: case MOVUPS: case VMOVUPS:
    case MOVDQA: case MOVDQU: case VMOVDQU: case VEXTRACTI128: out = right; break;
    case PCMPEQD: case PCMPGTD:
        for (unsigned i = 0; i < 4; ++i) {
            uint32_t a = left.d[i] ^ 0x80000000, b = right.d[i] ^ 0x80000000;
            if (d->op == PCMPEQD ? a == b : a > b) out.d[i] = UINT32_MAX;
        }
        break;
    case PSRLD:
        if (d->extra < 32)
            for (unsigned i = 0; i < 4; ++i) out.d[i] = right.d[i] >> d->extra;
        break;
    case VPSRLW:
        if (d->extra < 16)
            for (unsigned i = 0; i < n / 2; ++i)
                out.w[i] = (uint16_t)right.w[i] >> d->extra;
        break;
    case VBROADCASTI128:
        for (unsigned i = 0; i < 32; ++i) out.b[i] = right.b[i % 16];
        break;
    case SHA256MSG1: case SHA256MSG2: case SHA256RNDS2:
        out = sha_op(d->op, left, right, cpu->ymm[0]);
        break;
    case PALIGNR:
        for (unsigned i = 0; i < 16; ++i) {
            unsigned j = i + d->extra;
            if (j < 32) out.b[i] = j < 16 ? right.b[j] : left.b[j - 16];
        }
        break;
    case PBLENDW:
        for (unsigned i = 0; i < 8; ++i)
            out.w[i] = d->extra & (1u << i) ? right.w[i] : left.w[i];
        break;
    case PSHUFB: case VPSHUFB:
        for (unsigned i = 0; i < n; ++i)
            if (!(right.b[i] & 128)) out.b[i] = left.b[(i & 16) | (right.b[i] & 15)];
        break;
    case PSHUFD: case VPSHUFD:
        for (unsigned i = 0; i < n / 4; ++i)
            out.d[i] = right.d[(i & ~3u) + ((d->extra >> (2 * (i % 4))) & 3)];
        break;
    case PMADDWD: case VPMADDWD:
        /* Each signed product fits in int32_t; their sum can wrap. */
        for (unsigned i = 0; i < n / 2; ++i)
            out.d[i / 2] += (uint32_t)(left.w[i] * right.w[i]);
        break;
    case VPMULLD:
        for (unsigned i = 0; i < n / 4; ++i) out.d[i] = left.d[i] * right.d[i];
        break;
    case ADDPS: case MULPS: case VADDPS: case VMULPS:
        if ((cpu->mxcsr & ~63u) != 0x1f80) return UNSUPPORTED;
        for (unsigned i = 0; i < n / 4; ++i)
            out.d[i] = binary32(left.d[i], right.d[i], d->op == MULPS || d->op == VMULPS,
                                &cpu->mxcsr);
        break;
    case PSUBD: case VPSUBD:
        for (unsigned i = 0; i < n / 4; ++i) out.d[i] = left.d[i] - right.d[i];
        break;
    case PADDD: case VPADDD:
        for (unsigned i = 0; i < n / 4; ++i) out.d[i] = left.d[i] + right.d[i];
        break;
    case PADDQ: case VPADDQ:
        for (unsigned i = 0; i < n / 8; ++i) out.q[i] = left.q[i] + right.q[i];
        break;
    case PAND: case VPAND:
        for (unsigned i = 0; i < n; ++i) out.b[i] = left.b[i] & right.b[i];
        break;
    case POR: case VPOR:
        for (unsigned i = 0; i < n; ++i) out.b[i] = left.b[i] | right.b[i];
        break;
    case PXOR: case VPXOR:
        for (unsigned i = 0; i < n; ++i) out.b[i] = left.b[i] ^ right.b[i];
        break;
    case PCMPEQB: case VPCMPEQB:
        for (unsigned i = 0; i < n; ++i) out.b[i] = left.b[i] == right.b[i] ? 255 : 0;
        break;
    default: return INVALID;
    }
    memcpy(cpu->ymm[dest].b, out.b, n);
    if (d->vex) {
        memset(&cpu->upper[dest], 0, sizeof(Vector));
        if (n == 16) memset(cpu->ymm[dest].b + 16, 0, 16);
    }
    return STEP;
}

/* Commit one element at a time. A page fault restarts at the current
   element, even for overlapping moves and descending addresses. */
static enum X86Result transfer(Decode *d)
{
    X86 *x = d->x;
    U *r = x->cpu.gpr, bytes = d->bits / 8;
    U delta = x->cpu.rflags & (1u << 10) ? -bytes : bytes;
    int copy = d->op == MOVSB || d->op == MOVSQ;
    int repeat = d->prefix == 2;
    while (!repeat || r[RCX]) {
        U value = r[RAX];
        if (copy || d->op == LODSB) {
            const void *src = x86_ptr(x, r[RSI], bytes, READ);
            if (!src) return PAGE_FAULT;
            memcpy(&value, src, bytes);
        }
        if (d->op == LODSB) r[RAX] = value;
        else {
            void *dst = x86_ptr(x, r[RDI], bytes, WRITE);
            if (!dst) return PAGE_FAULT;
            memcpy(dst, &value, bytes);
            r[RDI] += delta;
        }
        if (d->op == LODSB || copy) r[RSI] += delta;
        if (!repeat) break;
        --r[RCX];
    }
    return STEP;
}

static enum X86Result compare_string(X86 *x, unsigned bits, int scan)
{
    U *r = x->cpu.gpr, flags = x->cpu.rflags;
    unsigned defined = x->defined, bytes = bits / 8;
    U delta = flags & (1u << 10) ? -(U)bytes : bytes;
    while (r[RCX]) {
        if ((!scan && !x86_ptr(x, r[RSI], bytes, READ)) || !x86_ptr(x, r[RDI], bytes, READ)) {
            /* A fault restarts at the current element with the original
               flags, not with the result of the last successful compare. */
            x->cpu.rflags = flags;
            x->defined = defined;
            return PAGE_FAULT;
        }
        U src = scan ? (uint8_t)r[RAX] : load(x, (Arg){MEM, r[RSI]}, bits);
        U dst = load(x, (Arg){MEM, r[RDI]}, bits);
        arithmetic(x, CMP, src, dst, bits);
        if (!scan) r[RSI] += delta;
        r[RDI] += delta;
        --r[RCX];
        if (scan ? src == dst : src != dst) break;
    }
    return STEP;
}

static enum X86Result scalar(Decode *d, U *next)
{
    X86 *x = d->x;
    unsigned w = d->bits, sw = d->src_bits ? d->src_bits : w;
    enum X86Op op = d->op;
    int reads = op != MOV && op != SETCC && op != POP && d->factors != 3;
    int writes = op != CMP && op != TEST && op != PUSH && d->factors != 1;
    if (d->dst.kind == MEM && !x86_ptr(x, d->dst.value, w / 8,
                                       (reads ? READ : 0) | (writes ? WRITE : 0)))
        return PAGE_FAULT;
    if (d->src.kind == MEM && op != LEA && !x86_ptr(x, d->src.value, sw / 8, READ))
        return PAGE_FAULT;
    U a = reads ? load(x, d->dst, w) : 0;
    U b = op == LEA ? d->src.value : load(x, d->src, sw);
    U z = 0, *sp = &x->cpu.gpr[RSP];
    switch (op) {
    case MOV: case MOVZX: case LEA: z = b; break;
    case MOVSX: z = sx(b, sw); break;
    case XCHG: store(x, d->src, w, a); z = b; break;
    case CDQ: z = b & top(w) ? mask(w) : 0; break;
    case BSWAP:
        for (unsigned i = 0; i < w; i += 8) z = (z << 8) | ((a >> i) & 255);
        break;
    case SHLX: case SHRX: case SARX: {
        unsigned count = x->cpu.gpr[d->vvvv] & (w - 1);
        z = op == SHLX ? b << count : b >> count;
        if (op == SARX && (b & top(w))) z |= mask(w) ^ (mask(w) >> count);
        break;
    }
    case BSF:
        update_flags(x, STATUS, !b ? ZF : 0, STATUS & ~ZF);
        if (!b) return STEP; /* Destination undefined. Keep the old value. */
        while (!(b & 1)) { ++z; b >>= 1; }
        break;
    case POPCNT:
        update_flags(x, STATUS, !b ? ZF : 0, 0);
        for (; b; b &= b - 1) ++z;
        break;
    case ADD: case ADC: case SUB: case SBB: case CMP:
        z = arithmetic(x, op, a, b, w);
        if (op == CMP) return STEP;
        break;
    case AND: case OR: case XOR: case TEST:
        z = op == XOR ? a ^ b : op == OR ? a | b : a & b;
        update_flags(x, STATUS, szp(z, w), AF);
        if (op == TEST) return STEP;
        break;
    case BT: case BTS:
        update_flags(x, CF, (a >> (b % w)) & 1, OF | SF | AF | PF);
        if (op == BT) return STEP;
        z = a | ((U)1 << (b % w));
        break;
    case STC: update_flags(x, CF, CF, 0); return STEP;
    case CPUID: {
        U *r = x->cpu.gpr;
        unsigned leaf = (uint32_t)r[RAX];
        if (leaf != 0 && leaf != 1 && !(leaf == 7 && !(uint32_t)r[RCX])) return UNSUPPORTED;
        const uint32_t *v = x->cpuid[leaf];
        r[RAX] = v[0]; r[RBX] = v[1]; r[RCX] = v[2]; r[RDX] = v[3];
        return STEP;
    }
    case XGETBV:
        if (!(x->cpuid[1][2] & (1u << 27))) return INVALID;
        if ((uint32_t)x->cpu.gpr[RCX]) return UNSUPPORTED;
        x->cpu.gpr[RAX] = (uint32_t)x->xcr0;
        x->cpu.gpr[RDX] = x->xcr0 >> 32;
        return STEP;
    case NOT: z = ~a; break;
    case INC: case DEC: {
        unsigned cf = x->cpu.rflags & CF, defined = x->defined & CF;
        z = arithmetic(x, op == INC ? ADD : SUB, a, 1, w);
        update_flags(x, CF, cf, CF & ~defined);
        break;
    }
    case NEG: z = arithmetic(x, SUB, 0, a, w); break;
    case ROL: case ROR: case SHL: case SHR: case SAR:
        z = shift(x, op, a, b, w);
        break;
    case MUL: case IMUL: multiply(d, a, b); return STEP;
    case DIV: case IDIV: return divide(d, a);
    case SETCC: z = condition(d->cc, x->cpu.rflags); break;
    case CMOVCC: z = condition(d->cc, x->cpu.rflags) ? b : a; break;
    case JMP: case JCC:
        if (op == JMP || condition(d->cc, x->cpu.rflags)) *next = b;
        return STEP;
    case PUSH: case CALL: {
        Arg stack = {MEM, *sp - w / 8};
        if (!x86_ptr(x, stack.value, w / 8, WRITE)) return PAGE_FAULT;
        store(x, stack, w, op == CALL ? *next : a);
        *sp = stack.value;
        if (op == CALL) *next = b;
        return STEP;
    }
    case LEAVE:
        *sp = d->src.value + w / 8;
        z = b;
        break;
    case POP: case RET:
        if (!x86_ptr(x, *sp, w / 8, READ)) return PAGE_FAULT;
        z = load(x, (Arg){MEM, *sp}, w);
        *sp += w / 8 + d->extra;
        if (op == RET) { *next = z; return STEP; }
        break;
    case NOP: case SYSCALL: return STEP;
    default: return INVALID;
    }
    store(x, d->dst, w, z);
    return STEP;
}

enum X86Result x86_step(X86 *x, enum X86Op *executed)
{
    if (x->os.exited) return HALT;
    /* Validate execute permission once on the common single-page path. */
    U off = x->cpu.rip - x->base;
    if (off >= x->size || !(x->permissions[off / PAGE] & EXEC)) return PAGE_FAULT;
    Decode d = { .x = x, .fetch = x->memory + off, .available = PAGE - off % PAGE };
    int valid = decode(&d);
    if (d.fault) return d.fault;
    if (!valid) return INVALID;
    U next = x->cpu.rip + d.length;
    if (d.dst.kind == REL) d.dst = (Arg){MEM, next + d.dst.value};
    if (d.src.kind == REL) {
        int branch = d.op == JMP || d.op == JCC || d.op == CALL;
        d.src = (Arg){branch ? IMM : MEM, next + d.src.value};
        if (branch) d.src_bits = 64;
    }
    enum X86Result result;
    if (d.op < CMPS) result = scalar(&d, &next);
    else if (d.op >= MOVDQU) result = simd(&d);
    else if (d.op >= MOVSB) result = transfer(&d);
    else result = compare_string(x, d.bits, d.op == SCASB);
    if (result != STEP) return result;
    if (executed) *executed = d.op;
    x->cpu.rip = next;
    return d.op == SYSCALL ? x86_syscall(x) : STEP;
}
