#include "model/x86.h"
#include "host.h"
#include "enc/simd.h"

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

_Static_assert(offsetof(Cpu, rip) == 128 && offsetof(Cpu, rflags) == 136 &&
               offsetof(Cpu, ymm) == 144 && offsetof(Cpu, mxcsr) == 656,
               "native.S layout");
Cpu initial, actual;
int native_avx;
static Features host;
enum { FAMILIES = 24 };
extern uint8_t arena[2 * PAGE], snapshot[];
extern void run_native(void);
static X86 x;
static uint8_t memory[2 * PAGE], pages[2];
static unsigned coverage[OP_COUNT], passed, mismatches;
static uint64_t seed = UINT64_C(0x853c49e6748fea9b);

static uint64_t random64(void)
{
    seed ^= seed >> 12;
    seed ^= seed << 25;
    seed ^= seed >> 27;
    return seed * UINT64_C(2685821657736338717);
}

#define LENGTH(a) (sizeof(a) / sizeof((a)[0]))
#define PICK(a) ((a)[random64() % LENGTH(a)])
static uint64_t sample(void)
{
    static const uint64_t edge[] = {
        0, 1, -1, INT64_MIN, INT64_MAX, INT32_MIN, INT32_MAX, UINT32_MAX,
        INT16_MIN, INT16_MAX, -128, 127, 0xff, 0xf, 16, -2, 31, 32, 63, 64,
        0x5555555555555555, 0xaaaaaaaaaaaaaaaa, 0x80000000, 0x8000, 0x80
    };
    return random64() & 1 ? random64() : PICK(edge);
}

static void inputs(void)
{
    static const uint32_t fp[] = {
        0, 0x80000000, 1, 0x80000001, 0x007fffff, 0x00800000, 0x3f800000,
        0x3f000000, 0x3f7fffff, 0x7f7fffff, 0x7f800000, 0xff800000,
        0x7fc00001, 0xffc01000, 0x7f800001, 0xff812345, 0xbf800000
    };
    initial.rflags = 0x202 | (random64() & STATUS);
    initial.mxcsr = 0x1f80;
    for (unsigned i = 0; i < 16; ++i) {
        initial.gpr[i] = sample();
        for (unsigned k = 0; k < (host.avx ? 8u : 4u); ++k)
            initial.ymm[i].d[k] = random64() % 4 ? random64() : PICK(fp);
    }
    initial.gpr[RSP] = (uintptr_t)arena + PAGE - 128;
    for (unsigned i = 0; i < PAGE; i += 8) {
        uint64_t v = random64();
        memcpy(arena + i, &v, 8);
    }
}

typedef struct {
    uint8_t code[128];
    uint8_t expected[128]; /* op+1 at instruction starts, zero elsewhere */
    unsigned n;
} Sequence;

/* Record the intended family before encoding. The model must recover it at
   the same PC; jumping into the middle of an encoding also fails the test. */
#define PUT(op, instruction) do {                           \
    if (c->n >= sizeof s->code) abort();                    \
    s->expected[c->n] = (op) + 1;                           \
    instruction;                                            \
    if (c->error) abort();                                  \
} while (0)

static void vector_op(Sequence *s, XCode *c, unsigned vl)
{
    static const struct {
        enum XVec encoding;
        enum X86Op legacy, vex;
    } forms[] = {
        {XV_PSUBD, PSUBD, VPSUBD},
        {XV_PADDD, PADDD, VPADDD}, {XV_PADDQ, PADDQ, VPADDQ}, {XV_PXOR, PXOR, VPXOR},
        {XV_PAND, PAND, VPAND}, {XV_POR, POR, VPOR}, {XV_PCMPEQB, PCMPEQB, VPCMPEQB},
        {XV_PMOVMSKB, PMOVMSKB, VPMOVMSKB}, {XV_ADDPS, ADDPS, VADDPS},
        {XV_MULPS, MULPS, VMULPS}, {XV_MOVDQU, MOVDQU, VMOVDQU},
        {XV_MOVDQU_ST, MOVDQU, VMOVDQU}, {XV_PMADDWD, PMADDWD, VPMADDWD},
        {XV_PSHUFD, PSHUFD, VPSHUFD}
    };
    unsigned src = random64() % 16, dst = random64() % 16;
    unsigned i = random64() % LENGTH(forms);
    enum XVec enc = forms[i].encoding;
    unsigned left = enc & XV_TWO ? 0 : vl ? random64() % 16 : dst;
    unsigned imm = enc & XV_IMM ? random64() & 255 : 0;
    PUT(vl ? forms[i].vex : forms[i].legacy, x_vec(c, enc, vl, dst, left, xr(src), imm));
}

/* An extension may be absent even if another one from the same generation
   is present. Exercise all available families and account for them below. */
static int supported(enum X86Op op)
{
    switch (op) {
    case TZCNT: return host.bmi;
    case LZCNT: return host.lzcnt;
    case POPCNT: return host.popcnt;
    case RORX: case SHLX: case SHRX: case SARX: return host.bmi2;
    case VFMADD231PS: return host.fma;
    case SHA256RNDS2: case SHA256MSG1: case SHA256MSG2: return host.sha;
    case VPBROADCASTB: case VPBROADCASTD: case VEXTRACTI128: return host.avx2;
    case VMOVDQU: case VPADDD: case VPADDQ: case VPXOR: case VPAND: case VPOR:
    case VPCMPEQB: case VPMOVMSKB: case VADDPS: case VMULPS: case VMOVD:
    case VPMADDWD: case VPSHUFD: case VPMULLD: case VPSUBD: case VPSLLD:
    case VPSRLD: case VZEROUPPER: return host.avx;
    default: return 1;
    }
}

static void bit_ops(Sequence *s, XCode *c, unsigned r, unsigned t, int shift)
{
    unsigned w = random64() & 1 ? 64 : 32;
    initial.gpr[RDI] = (uintptr_t)arena + random64() % (PAGE - 8);
    XRM source = random64() & 1 ? xm(X_DI, 0) : xr(t);
    if (shift && host.bmi2) {
        static const enum XBitShift enc[] = {X_RORX, X_SHLX, X_SHRX, X_SARX};
        static const enum X86Op ops[] = {RORX, SHLX, SHRX, SARX};
        unsigned k = random64() % LENGTH(ops);
        unsigned count = k ? random64() % 16 : (uint8_t)sample();
        PUT(ops[k], x_bit_shift(c, enc[k], w, r, source, count));
        /* Check that shifts do not modify flags, including carry. */
        PUT(SETCC, x_set(c, X_B, xr(r == R8 ? R9 : R8)));
    } else if (!shift && (host.bmi || host.lzcnt || host.popcnt)) {
        static const enum XCount enc[] = {X_TZCNT, X_LZCNT, X_POPCNT};
        static const enum X86Op ops[] = {TZCNT, LZCNT, POPCNT};
        unsigned k = random64() % LENGTH(ops);
        while (!supported(ops[k])) k = (k + 1) % LENGTH(ops);
        if (random64() % 3 == 0) w = 16;
        PUT(ops[k], x_count(c, enc[k], w, r, source));
    } else PUT(BSWAP, x_bswap(c, w, r));
}

static void packed_shift(Sequence *s, XCode *c, unsigned r, unsigned t)
{
    unsigned vl = !host.avx ? 0 : random64() % (host.avx2 ? 3 : 2) * 128;
    unsigned left = vl ? random64() % 16 : r;
    int right = random64() & 1;
    enum XVec encoding = right ? XV_PSRLD : XV_PSLLD;
    enum X86Op op = right ? (vl ? VPSRLD : PSRLD) : (vl ? VPSLLD : PSLLD);
    unsigned count = random64() % 40;
    if (random64() & 1) {
        PUT(op, x_vshift(c, encoding, vl, r, left, count));
    } else {
        initial.ymm[t].q[0] = random64() % 3 ? count : sample();
        initial.gpr[RDI] = (uintptr_t)arena + PAGE - 16;
        XRM src = random64() % 3 ? xr(t) : xm(X_DI, 0);
        PUT(op, x_vec(c, encoding, vl, r, left, src, 0));
    }
}

static void extra_vectors(Sequence *s, XCode *c, unsigned family, unsigned r, unsigned t)
{
    unsigned vl = random64() & 1 ? 128 : 256;
    int mem = random64() & 1;
    XRM src = mem ? xm(X_DI, 0) : xr(t);
    if (family == 19 && host.avx2) {
        int word = random64() & 1;
        initial.gpr[RDI] = (uintptr_t)arena + PAGE - (word ? 4 : 1);
        enum XVec enc = word ? XV_VPBROADCASTD : XV_VPBROADCASTB;
        PUT(word ? VPBROADCASTD : VPBROADCASTB, x_vec(c, enc, vl, r, 0, src, 0));
    } else if ((family == 20 || family == 21) && host.fma) {
        initial.gpr[RDI] = (uintptr_t)arena + 1 + random64() % (PAGE - 32);
        unsigned left = random64() % 16;
        PUT(VFMADD231PS, x_vec(c, XV_VFMADD231PS, vl, r, left, src, 0));
        if (family == 21) {
            PUT(VFMADD231PS, x_vec(c, XV_VFMADD231PS, vl, t, r, xr(left), 0));
        }
    } else if (family == 22 && host.sha) {
        static const enum XVec enc[] = {XV_SHA256RNDS2, XV_SHA256MSG1, XV_SHA256MSG2};
        static const enum X86Op ops[] = {SHA256RNDS2, SHA256MSG1, SHA256MSG2};
        unsigned i = random64() % LENGTH(ops);
        initial.gpr[RDI] = (uintptr_t)arena + 16 * (random64() % (PAGE / 16));
        PUT(ops[i], x_vec(c, enc[i], 0, r, r, src, 0));
    } else {
        PUT(BSWAP, x_bswap(c, (random64() & 1) ? 64 : 32, r));
    }
}

/* Addresses and branch targets are bounded by construction. The harness
   never executes instructions supplied by a file or another program. */
static void generate(Sequence *s, unsigned index)
{
    XFix fix[4];
    XCode out = x_init(s->code, sizeof s->code, fix, LENGTH(fix)), *c = &out;
    XLabel fn = {0}, done = {0};
    unsigned w = 8u << (random64() % 4), r = random64() % 16, t = random64() % 16;
    unsigned cc = random64() % 16;
    uint64_t *g = initial.gpr;
    switch (index % FAMILIES) {
    case 0: case 1: case 2: {
        static const enum X86Op alu[] = {ADD, OR, ADC, SBB, AND, SUB, XOR, CMP};
        unsigned n = 2 + random64() % 7;
        for (unsigned i = 0; i < n; ++i) {
            enum XAlu op = random64() % LENGTH(alu);
            t = random64() % 16;
            if (random64() % 3) {
                PUT(alu[op], x_alu(c, op, w, r, xr(t), random64() & 1));
            } else {
                int32_t v = (int32_t)sample();
                if (w == 8 || (random64() & 1)) v = (int8_t)v;
                else if (w == 16) v = (int16_t)v;
                PUT(alu[op], x_imm(c, op, w, xr(r), v));
            }
            r = t;
        }
        break;
    }
    case 3: {
        static const enum XShift shift[] = {X_ROL, X_ROR, X_SHL, X_SHR, X_SAR};
        static const enum X86Op ops[] = {ROL, ROR, SHL, SHR, SAR};
        static const enum X86Op unary[] = {INC, DEC, NOT, NEG};
        unsigned u = random64() % LENGTH(unary), j = random64() % LENGTH(shift);
        int counts[] = {X_CL, 1, (uint8_t)sample()};
        PUT(unary[u], x_unary(c, u, w, xr(r)));
        PUT(ops[j], x_shift(c, shift[j], w, xr(r), PICK(counts)));
        break;
    }
    case 4: {
        int sign = random64() & 1;
        PUT(sign ? IMUL : MUL, x_unary(c, sign ? X_IMUL : X_MUL, w, xr(r)));
        PUT(SETCC, x_set(c, X_B, xr(X_BX)));
        PUT(SETCC, x_set(c, X_O, xr(X_CH)));
        break;
    }
    case 5: {
        int sign = random64() & 1;
        /* Double-width dividend is a sign/zero extension. |divisor| >= 2. */
        g[RBX] = (sample() & 0x3f) + 2;
        if (sign && (random64() & 1)) g[RBX] = -g[RBX];
        uint64_t high = sign && (g[RAX] >> (w - 1) & 1) ? UINT64_MAX : 0;
        if (w == 8) g[RAX] = (g[RAX] & ~UINT64_C(0xff00)) | (high & 0xff00);
        else g[RDX] = high;
        PUT(sign ? IDIV : DIV, x_unary(c, sign ? X_IDIV : X_DIV, w, xr(X_BX)));
        PUT(MOV, x_alu(c, X_MOV, 64, X_R11, xr(X_AX), 0));
        break;
    }
    case 6:
        if (w == 8) w = 64;
        PUT(IMUL, x_imul(c, w, r, xr(t)));
        PUT(IMUL, x_imuli(c, w, t, xr(r), (int16_t)sample()));
        break;
    case 7:
        g[RDI] = (uintptr_t)arena + 256;
        g[R12] = random64() % 128;
        PUT(LEA, x_lea(c, 64, X_R10, xs(X_DI, X_R12, 8, -31)));
        PUT(MOV, x_alu(c, X_MOV, w, r, xm(X_R10, 0), 1));
        PUT(ADD, x_imm(c, X_ADD, 64, xm(X_R10, 0), (int8_t)sample()));
        PUT(MOV, x_alu(c, X_MOV, 64, X_SI, xm(X_R10, 0), 0));
        break;
    case 8:
        PUT(PUSH, x_stack(c, 0, 64, xr(X_R12)));
        PUT(POP, x_stack(c, 1, 64, xr(X_AX)));
        PUT(CALL, x_branch(c, X_CALL, &fn, 0));
        PUT(JMP, x_branch(c, X_JMP, &done, random64() & 1));
        x_bind(c, &fn);
        PUT(ADC, x_alu(c, X_ADC, 64, X_AX, xr(X_BX), 0));
        PUT(RET, x_simple(c, X_RET));
        x_bind(c, &done);
        break;
    case 9:
        PUT(CMP, x_alu(c, X_CMP, 64, X_AX, xr(X_BX), 0));
        PUT(SETCC, x_set(c, cc, xr(X_CX)));
        PUT(CMOVCC, x_cmov(c, cc, 64, X_R10, xr(X_DX)));
        PUT(JCC, x_branch(c, cc, &done, random64() & 1));
        PUT(SUB, x_alu(c, X_SUB, 64, X_AX, xr(X_SI), 0));
        x_bind(c, &done);
        break;
    case 10: case 11: case 12: {
        unsigned vl = host.avx ? (index % FAMILIES - 10) * 128 : 0;
        if (vl == 256 && !host.avx2) vl = 128;
        for (unsigned i = 0; i < 4; ++i) vector_op(s, c, vl);
        if (vl) PUT(VPMULLD, x_vec(c, XV_VPMULLD, vl, 8, r, xr(t), 0));
        if (vl == 256) {
            PUT(VEXTRACTI128, x_vec(c, XV_VEXTRACTI128, 256, 8, 0, xr(9), random64() & 1));
        }
        PUT(vl ? VMOVD : MOVD, x_movd(c, vl != 0, 32, r, xr(t), 1));
        break;
    }
    case 13:
        g[RDI] = (uintptr_t)arena + 1 + random64() % 3600;
        PUT(MOVDQU, x_vec(c, XV_MOVDQU, 0, 8, 0, xm(X_DI, 0), 0));
        PUT(MOVDQU, x_vec(c, XV_MOVDQU_ST, 0, 8, 0, xm(X_DI, 16), 0));
        if (!host.avx2) {
            if (host.avx) PUT(VZEROUPPER, x_simple(c, X_VZEROUPPER));
            break;
        }
        PUT(VMOVDQU, x_vec(c, XV_MOVDQU, 256, 2, 0, xm(X_DI, 0), 0));
        PUT(VPADDD, x_vec(c, XV_PADDD, 256, 1, 2, xm(X_DI, 32), 0));
        PUT(VMOVDQU, x_vec(c, XV_MOVDQU_ST, 256, 1, 0, xm(X_DI, 64), 0));
        PUT(VPMOVMSKB, x_vec(c, XV_PMOVMSKB, 256, X_BX, 0, xr(1), 0));
        PUT(VEXTRACTI128, x_vec(c, XV_VEXTRACTI128, 256, 1, 0, xm(X_DI, 96), 1));
        PUT(VMOVD, x_movd(c, 1, 32, 1, xm(X_DI, 112), 1));
        PUT(VZEROUPPER, x_simple(c, X_VZEROUPPER));
        break;
    case 14:
        PUT(NOP, x_simple(c, X_NOP));
        PUT(MOVZX, x_extend(c, 0, 32, t, 8, xr(r)));
        PUT(MOVSX, x_extend(c, 1, 64, r, 16, xr(t)));
        PUT(MOVSX, x_extend(c, 1, 64, X_DX, 32, xr(X_AX)));
        PUT(TEST, x_alu(c, X_TEST, 64, X_CX, xr(X_DX), 0));
        break;
    case 15:
        if (index % 4096 == 15) {
            /* Controlled write(-1, NULL, 0) returns -EBADF, preserving flags. */
            g[RAX] = 1; g[RDI] = -1; g[RSI] = g[RDX] = 0;
            PUT(NOP, x_simple(c, X_NOP));
            PUT(SYSCALL, x_simple(c, X_SYSCALL));
        } else {
            PUT(MOV, x_imm(c, X_MOV, 64, xr(X_AX), (int64_t)sample()));
            PUT(ADD, x_alu(c, X_ADD, 64, X_AX, xr(X_BX), 0));
            PUT(ADC, x_alu(c, X_ADC, 64, X_R9, xr(X_DX), 0));
            PUT(SBB, x_alu(c, X_SBB, 64, X_AX, xr(X_SI), 0));
        }
        break;
    case 16: case 17:
        bit_ops(s, c, r, t, index % FAMILIES == 17);
        break;
    case 18:
        packed_shift(s, c, r, t);
        break;
    default:
        extra_vectors(s, c, index % FAMILIES, r, t);
        break;
    }
    if (!x_link(c)) abort();
    s->n = c->n;
}

static void define_flags(Sequence *s)
{
    XCode out = x_init(s->code, sizeof s->code, NULL, 0), *c = &out;
    c->n = s->n;
    PUT(CMP, x_alu(c, X_CMP, 64, X_AX, xr(X_CX), 0));
    s->n = c->n;
}

static _Noreturn void fail(unsigned index, Sequence *s, const char *where)
{
    ++mismatches;
    fprintf(stderr, "diff_mismatches=%u sequence %u (%s):", mismatches, index, where);
    for (unsigned j = 0; j < s->n; ++j) fprintf(stderr, " %02x", s->code[j]);
    fputc('\n', stderr);
    exit(1);
}

static void compare(unsigned index, Sequence *s)
{
    Cpu *c = &x.cpu;
    for (unsigned i = 0; i < 16; ++i) {
        if (actual.gpr[i] != c->gpr[i]) {
            fprintf(stderr, "gpr[%u] model=%016" PRIx64 " cpu=%016" PRIx64 "\n",
                    i, c->gpr[i], actual.gpr[i]);
            fail(index, s, "register");
        }
        for (unsigned j = 0; j < 8; ++j) {
            if (actual.ymm[i].d[j] != c->ymm[i].d[j]) {
                fprintf(stderr, "ymm%u[%u] model=%08x cpu=%08x\n", i, j,
                        c->ymm[i].d[j], actual.ymm[i].d[j]);
                fail(index, s, "vector");
            }
        }
    }
    if (actual.rip != c->rip) fail(index, s, "rip");
    if ((actual.rflags ^ c->rflags) & ~(uint64_t)(STATUS & ~x.defined)) {
        fprintf(stderr, "flags model=%lx cpu=%lx defined=%x\n", c->rflags,
                actual.rflags, x.defined);
        fail(index, s, "rflags");
    }
    if (actual.mxcsr != c->mxcsr) {
        fprintf(stderr, "mxcsr model=%x cpu=%x\n", c->mxcsr, actual.mxcsr);
        fail(index, s, "mxcsr");
    }
    if (memcmp(memory, arena, sizeof memory)) fail(index, s, "memory");
}

/* Complement model/CPU agreement with end-to-end operand oracles. A wrong
   register or address in the encoder could otherwise fool both executions. */
static void operands(unsigned index, Sequence *s, const uint8_t *data)
{
    uint64_t *before = initial.gpr, *after = actual.gpr;
    switch (index % FAMILIES) {
    case 7: {
        uint64_t addr = before[RDI] + 8 * before[R12] - 31, value;
        memcpy(&value, arena + (addr - (uintptr_t)arena), 8);
        if (after[R10] != addr || after[RSI] != value) fail(index, s, "indexed memory");
        break;
    }
    case 8: {
        uint64_t sum = before[R12] + before[RBX] + (initial.rflags & CF);
        if (after[RAX] != sum || after[RSP] != before[RSP]) fail(index, s, "call/adc");
        break;
    }
    case 9: {
        unsigned take = after[RCX] & 255;
        if (take > 1 || after[R10] != (take ? before[RDX] : before[R10]) ||
            after[RAX] != before[RAX] - (take ? 0 : before[RSI])) fail(index, s, "condition");
        break;
    }
    case 13: {
        size_t off = before[RDI] - (uintptr_t)arena;
        if (!host.avx2) {
            if (memcmp(arena + off + 16, data + off, 16)) fail(index, s, "SSE store");
            break;
        }
        uint32_t words[8], second[8];
        memcpy(words, data + off, 16);
        memcpy(words + 4, data + off, 16);
        memcpy(second, data + off + 32, 32);
        for (unsigned i = 0; i < 8; ++i) words[i] += second[i];
        if (memcmp(arena + off + 16, data + off, 16) ||
            memcmp(arena + off + 64, words, 32) || memcmp(arena + off + 96, words + 4, 16) ||
            memcmp(arena + off + 112, words, 4)) fail(index, s, "SIMD store");
        break;
    }
    case 15:
        if (index % 4096 == 15 && after[RAX] != (uint64_t)-EBADF) fail(index, s, "write");
        break;
    }
}

static int check(unsigned index, Sequence *s, const uint8_t *data)
{
    size_t start = sizeof memory - s->n;
    initial.rip = (uintptr_t)arena + start;
    memcpy(arena, data, PAGE);
    if (mprotect(arena + PAGE, PAGE, PROT_READ | PROT_WRITE)) abort();
    memcpy(arena + start, s->code, s->n);
    if (mprotect(arena + PAGE, PAGE, PROT_READ | PROT_EXEC)) abort();
    memcpy(memory, arena, sizeof memory);
    x.cpu = initial;
    x.defined = STATUS;
    for (unsigned k = 0; x.cpu.rip != (uintptr_t)snapshot; ++k) {
        uint64_t off = x.cpu.rip - initial.rip;
        if (off >= s->n || !s->expected[off]) fail(index, s, "instruction boundary");
        enum X86Op op;
        if (k == 64 || x86_step(&x, &op) != STEP) fail(index, s, "step");
        if (s->expected[off] != op + 1) fail(index, s, "decoded mnemonic");
        ++coverage[op];
    }
    run_native();
    compare(index, s);
    operands(index, s, data);
    return x.defined == STATUS;
}

static void differential(unsigned count)
{
    uint64_t base = (uintptr_t)arena;
    if (base + sizeof memory != (uintptr_t)snapshot || base % PAGE) abort();
    if (mmap(arena, sizeof memory, PROT_READ | PROT_WRITE,
             MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) != arena) abort();
    if (!x86_init(&x, base, sizeof memory, memory, pages, base)) abort();
    pages[0] = READ | WRITE;
    pages[1] = READ | EXEC;
    for (unsigned i = 0; i < count; ++i) {
        Sequence seq = {0};
        uint8_t data[PAGE];
        inputs();
        memcpy(data, arena, PAGE);
        generate(&seq, i);
        /* First check the raw result, including every defined flag. If a
           flag is architecturally undefined, also replay with a trailing
           cmp so every final sequence compares the entire unmasked word. */
        if (!check(i, &seq, data)) {
            define_flags(&seq);
            if (!check(i, &seq, data)) fail(i, &seq, "undefined flags");
        }
        ++passed;
    }
    unsigned tested = 0;
    for (unsigned op = 0; op < OP_COUNT; ++op) {
        if (coverage[op]) ++tested;
        if (!coverage[op] && supported(op)) {
            fprintf(stderr, "untested opcode %u\n", op);
            exit(1);
        }
    }
    printf("native_families=%u unavailable=%u\n", tested, OP_COUNT - tested);
    printf("instructions_modeled=%u diff_sequences=%u diff_mismatches=%u\n",
           (unsigned)OP_COUNT, passed, mismatches);
}

int main(int argc, char **argv)
{
    host = host_features();
    native_avx = host.avx;
    printf("avx=%d avx2=%d fma=%d bmi=%d bmi2=%d lzcnt=%d popcnt=%d sha=%d\n",
           host.avx, host.avx2, host.fma, host.bmi, host.bmi2, host.lzcnt, host.popcnt, host.sha);
    fflush(stdout);
    unsigned count = argc > 1 ? strtoul(argv[1], NULL, 0) : 262144;
    if (count < 10000) return 1;
    pid_t child = fork();
    if (child == 0) {
        differential(count);
        return 0;
    }
    int status;
    if (child < 0 || waitpid(child, &status, 0) < 0) return 1;
    if (WIFSIGNALED(status)) fprintf(stderr, "child received signal %d\n", WTERMSIG(status));
    return !WIFEXITED(status) || WEXITSTATUS(status) != 0;
}
