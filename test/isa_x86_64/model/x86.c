#include "x86.h"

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
    unsigned available;
    unsigned length, rex, prefix, vex, vvvv, vector_bytes;
    enum X86Result fault;
    enum X86Op op;
    Arg dst, src;
    unsigned bits, src_bits, cc, factors;
    U extra;
} Decode;

static U mask(unsigned w) { return UINT64_MAX >> (64 - w); }
static U top(unsigned w) { return UINT64_C(1) << (w - 1); }
static U sx(U v, unsigned w) { return (v ^ top(w)) - top(w); }
static Arg imm(U v) { return (Arg){IMM, v}; }
static Arg reg(unsigned r) { return (Arg){REG, r}; }

static U take(Decode *d, unsigned count)
{
    if (d->fault) return 0;
    if (d->length + count > 15) { d->fault = INVALID; return 0; }
    const uint8_t *p = d->length + count <= d->available
                     ? d->fetch + d->length
                     : x86_ptr(d->x, d->x->cpu.rip + d->length, count, EXEC);
    if (!p) { d->fault = PAGE_FAULT; return 0; }
    d->length += count;
    U value = 0;
    memcpy(&value, p, count);
    return value;
}

static unsigned byte(Decode *d) { return take(d, 1); }
static U literal(Decode *d, unsigned w)
{
    return w == 64 ? sx(take(d, 4), 32) : take(d, w / 8);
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
    unsigned mod = m >> 6, base = m & 7;
    unsigned ext = (d->rex & 1) << 3;
    if (mod == 3) return field(d, base | ext, bits);
    if (!mod && base == 5) return (Arg){REL, sx(take(d, 4), 32)};
    U *r = d->x->cpu.gpr, a = 0;
    if (base == 4) {
        unsigned sib = byte(d), index = ((sib >> 3) & 7) | ((d->rex & 2) << 2);
        if (index != RSP) a = r[index] << (sib >> 6);
        base = sib & 7;
        if (!mod && base == 5) return (Arg){MEM, a + sx(take(d, 4), 32)};
    }
    base |= ext;
    a += r[base];
    if (base == RSP && d->op == POP) a += bits / 8;
    if (mod == 1) a += sx(byte(d), 8);
    if (mod == 2) a += sx(take(d, 4), 32);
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

static int vector(Decode *d, unsigned code)
{
    int vex = d->vex;
    enum X86Op op;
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
        case 0x7e: /* Only the low dword store to r/m32. */
            if (d->vvvv || d->vector_bytes != 16 || (d->rex & 8)) return 0;
            d->bits = 32;
            return pair(d, vex ? VMOVD : MOVD, 1);
        case 0x70:
            if (d->vvvv) return 0;
            pair(d, vex ? VPSHUFD : PSHUFD, 0);
            d->extra = byte(d);
            return 1;
        case 0x72: { /* Immediate dword shift, destination in VEX.vvvv. */
            unsigned m = byte(d), ext = (m >> 3) & 7;
            if ((m >> 6) != 3 || (ext != 2 && ext != 6)) return 0;
            Arg input = rm(d, m, 128);
            d->dst = vex ? reg(d->vvvv) : input;
            d->vvvv = input.value;
            d->src = imm(byte(d));
            d->op = ext == 2 ? (vex ? VPSRLD : PSRLD) : (vex ? VPSLLD : PSLLD);
            return 1;
        }
        case 0xd2: op = vex ? VPSRLD : PSRLD; break;
        case 0xf2: op = vex ? VPSLLD : PSLLD; break;
        case 0xfa: op = vex ? VPSUBD : PSUBD; break;
        case 0xf5: op = vex ? VPMADDWD : PMADDWD; break;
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
    if ((code >> 4) == 4) return pair(d, CMOVCC, 0);
    if ((code >> 4) == 8) {
        d->op = JCC;
        d->src = (Arg){REL, sx(take(d, 4), 32)};
        return 1;
    }
    if ((code >> 4) == 9) {
        d->op = SETCC;
        d->bits = 8;
        d->dst = rm(d, byte(d), 8);
        return 1;
    }
    if ((code & 0xf8) == 0xc8) {
        if (d->bits == 16 || d->prefix) return 0;
        d->op = BSWAP;
        d->src = d->dst = reg((code & 7) | ((d->rex & 1) << 3));
        return 1;
    }
    switch (code) {
    case 0x38: {
        unsigned sha = byte(d);
        if (d->prefix || sha < 0xcb || sha > 0xcd) return 0;
        return pair(d, SHA256RNDS2 + sha - 0xcb, 0);
    }
    case 0x05: d->op = SYSCALL; return 1;
    case 0xaf: d->factors = 2; return pair(d, IMUL, 0);
    case 0xb6: case 0xb7: case 0xbe: case 0xbf:
        d->src_bits = code & 1 ? 16 : 8;
        return pair(d, code & 8 ? MOVSX : MOVZX, 0);
    default: return vector(d, code);
    }
}

static int decode(Decode *d)
{
    unsigned code, has_f3 = 0, has_66 = 0;
    d->vector_bytes = 16;
    for (;;) {
        code = byte(d);
        if (code == 0x66 || code == 0xf3) {
            has_f3 |= code == 0xf3;
            has_66 |= code == 0x66;
            d->prefix = code == 0x66 ? 1 : 2;
            d->rex = 0;
        } else if ((code & 0xf0) == 0x40) d->rex = code;
        else break;
    }
    unsigned stack = d->prefix == 1 ? 16 : 64;
    unsigned w = d->bits = d->rex & 8 ? 64 : d->prefix == 1 ? 16 : 32;
    unsigned r = (code & 7) | ((d->rex & 1) << 3);
    if (code == 0x0f) {
        unsigned op = byte(d);
        if (has_f3 && (op == 0xbc || op == 0xbd || op == 0xb8)) {
            d->bits = d->rex & 8 ? 64 : has_66 ? 16 : 32;
            return pair(d, op == 0xbc ? TZCNT : op == 0xbd ? LZCNT : POPCNT, 0);
        }
        return extended(d, op);
    }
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
            d->bits = (v & 128) ? 64 : 32;
            return pair(d, d->prefix == 1 ? SHLX : d->prefix == 2 ? SARX : SHRX, 0);
        }
        if (map == 3 && op == 0xf0 && d->prefix == 3 && !d->vvvv && d->vector_bytes == 16) {
            d->bits = (v & 128) ? 64 : 32;
            pair(d, RORX, 0);
            d->extra = byte(d);
            return 1;
        }
        if (d->prefix != 1) return 0;
        if (map == 2 && op == 0xb8 && !(v & 128)) return pair(d, VFMADD231PS, 0);
        if (map == 2 && (op == 0x78 || op == 0x58) && !d->vvvv && !(v & 128))
            return pair(d, op == 0x78 ? VPBROADCASTB : VPBROADCASTD, 0);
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
        d->src = (Arg){REL, sx(byte(d), 8)};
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
    case 0x63:
        d->src_bits = w == 64 ? 32 : w;
        return pair(d, MOVSX, 0);
    case 0x68: case 0x6a:
        d->op = PUSH;
        d->bits = stack;
        d->dst = imm(code == 0x68 ? literal(d, stack) : sx(byte(d), 8));
        return 1;
    case 0x69: case 0x6b:
        d->factors = 3;
        pair(d, IMUL, 0);
        d->extra = code == 0x69 ? literal(d, w) : sx(byte(d), 8);
        return 1;
    case 0x80: case 0x81: case 0x83:
        if (code == 0x80) d->bits = 8;
        m = byte(d);
        d->op = ADD + ((m >> 3) & 7);
        d->dst = rm(d, m, d->bits);
        d->src = imm(code == 0x83 ? sx(byte(d), 8) : literal(d, d->bits));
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
    case 0x90: d->op = NOP; return !(d->rex & 1);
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
        d->src = (Arg){REL, code == 0xeb ? sx(byte(d), 8) : sx(take(d, 4), 32)};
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

static U load(X86 *x, Arg a, unsigned w)
{
    U v = 0;
    switch (a.kind) {
    case REG: v = x->cpu.gpr[a.value]; break;
    case HIGH: v = x->cpu.gpr[a.value] >> 8; break;
    case MEM: memcpy(&v, x->memory + (a.value - x->base), w / 8); break;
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

static uint32_t rotr32(uint32_t v, unsigned k) { return (v >> k) | (v << (32 - k)); }

/* Legacy SHA instructions consume low XMM lanes only. RNDS2 receives
   {H,G,D,C}, {F,E,B,A} from low to high and two round terms from XMM0. */
static Vector sha256(enum X86Op op, Vector dst, Vector src, Vector terms)
{
    Vector out = {0};
    if (op == SHA256MSG1 || op == SHA256MSG2) {
        for (unsigned i = 0; i < 4; ++i) {
            if (op == SHA256MSG1) {
                uint32_t t = i == 3 ? src.d[0] : dst.d[i + 1];
                out.d[i] = dst.d[i] + (rotr32(t, 7) ^ rotr32(t, 18) ^ (t >> 3));
            } else {
                uint32_t t = i < 2 ? src.d[i + 2] : out.d[i - 2];
                out.d[i] = dst.d[i] + (rotr32(t, 17) ^ rotr32(t, 19) ^ (t >> 10));
            }
        }
        return out;
    }
    uint32_t a = src.d[3], b = src.d[2], c = dst.d[3], d = dst.d[2];
    uint32_t e = src.d[1], f = src.d[0], g = dst.d[1], h = dst.d[0];
    for (unsigned i = 0; i < 2; ++i) {
        uint32_t s0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t s1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t t1 = h + s1 + ((e & f) ^ (~e & g)) + terms.d[i];
        uint32_t t2 = s0 + ((a & b) ^ (a & c) ^ (b & c));
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    out.d[0] = f; out.d[1] = e; out.d[2] = b; out.d[3] = a;
    return out;
}

static enum X86Result simd(Decode *d)
{
    X86 *x = d->x;
    Cpu *cpu = &x->cpu;
    unsigned n = d->vector_bytes;
    if (d->op == VZEROUPPER) {
        for (unsigned i = 0; i < 16; ++i) memset(cpu->ymm[i].b + 16, 0, 16);
        return STEP;
    }
    if (d->op == MOVD || d->op == VMOVD) {
        if (d->dst.kind == MEM && !x86_ptr(x, d->dst.value, 4, WRITE)) return PAGE_FAULT;
        store(x, d->dst, 32, cpu->ymm[d->src.value].d[0]);
        return STEP;
    }
    Vector right = {0};
    if (d->src.kind == IMM) {
        right.q[0] = d->src.value;
    } else if (d->src.kind == MEM) {
        if (!d->vex && d->op != MOVDQU && d->src.value % 16) return GENERAL_PROTECTION;
        unsigned size = n;
        if (d->op == VPBROADCASTB) size = 1;
        if (d->op == VPBROADCASTD) size = 4;
        if (d->op == VPSLLD || d->op == VPSRLD) size = 16;
        void *p = x86_ptr(x, d->src.value, size, READ);
        if (!p) return PAGE_FAULT;
        memcpy(right.b, p, size);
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
    case SHA256RNDS2: case SHA256MSG1: case SHA256MSG2:
        out = sha256(d->op, left, right, cpu->ymm[0]);
        break;
    case VPBROADCASTB:
        memset(out.b, right.b[0], n);
        break;
    case VPBROADCASTD:
        for (unsigned i = 0; i < n / 4; ++i) out.d[i] = right.d[0];
        break;
    case PSLLD: case PSRLD: case VPSLLD: case VPSRLD:
        if (right.q[0] < 32) {
            int lshift = d->op == VPSLLD || d->op == PSLLD;
            for (unsigned i = 0; i < n / 4; ++i)
                out.d[i] = lshift ? left.d[i] << right.q[0] : left.d[i] >> right.q[0];
        }
        break;
    case PSUBD: case VPSUBD:
        for (unsigned i = 0; i < n / 4; ++i) out.d[i] = left.d[i] - right.d[i];
        break;
    case VFMADD231PS:
        if ((cpu->mxcsr & ~63u) != 0x1f80) return UNSUPPORTED;
        for (unsigned i = 0; i < n / 4; ++i)
            out.d[i] = fma32(left.d[i], right.d[i], cpu->ymm[dest].d[i], &cpu->mxcsr);
        break;
    case PMOVMSKB: case VPMOVMSKB:
        cpu->gpr[dest] = 0;
        for (unsigned i = 0; i < n; ++i) cpu->gpr[dest] |= (U)(right.b[i] >> 7) << i;
        return STEP;
    case MOVDQU: case VMOVDQU: case VEXTRACTI128: out = right; break;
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
    if (d->vex && n == 16) memset(cpu->ymm[dest].b + 16, 0, 16);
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
    case TZCNT: case LZCNT:
        while (z < w && !(b & (op == TZCNT ? (U)1 << z : top(w) >> z))) ++z;
        update_flags(x, STATUS, (!b ? CF : 0) | (!z ? ZF : 0), STATUS & ~(CF | ZF));
        break;
    case POPCNT:
        for (U v = b; v; v &= v - 1) ++z;
        update_flags(x, STATUS, b ? 0 : ZF, 0);
        break;
    case BSWAP:
        for (unsigned i = 0; i < w; i += 8) z = (z << 8) | ((b >> i) & 255);
        break;
    case SHLX: case SHRX: case SARX: case RORX: {
        unsigned count = (op == RORX ? d->extra : x->cpu.gpr[d->vvvv]) & (w - 1);
        z = op == SHLX ? b << count : b >> count;
        if (op == RORX && count) z |= b << (w - count);
        if (op == SARX && count && (b & top(w))) z |= mask(w) << (w - count);
        break;
    }
    case MOV: case MOVZX: case LEA: z = b; break;
    case MOVSX: z = sx(b, sw); break;
    case ADD: case ADC: case SUB: case SBB: case CMP:
        z = arithmetic(x, op, a, b, w);
        if (op == CMP) return STEP;
        break;
    case AND: case OR: case XOR: case TEST:
        z = op == XOR ? a ^ b : op == OR ? a | b : a & b;
        update_flags(x, STATUS, szp(z, w), AF);
        if (op == TEST) return STEP;
        break;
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
    enum X86Result result = d.op >= MOVDQU ? simd(&d) : scalar(&d, &next);
    if (result != STEP) return result;
    if (executed) *executed = d.op;
    x->cpu.rip = next;
    return d.op == SYSCALL ? x86_syscall(x) : STEP;
}
