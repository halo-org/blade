#include "model/x86.h"
#include "enc/simd.h"
#include "branch_matrix.h"

#include <cpuid.h>
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

_Static_assert(offsetof(Cpu, rip) == 128 && offsetof(Cpu, rflags) == 136 &&
               offsetof(Cpu, ymm) == 144 && offsetof(Cpu, mxcsr) == 656 &&
               offsetof(Cpu, k) == 660 && offsetof(Cpu, upper) == 680,
               "native.S layout");
Cpu initial, actual;
uint8_t extended_state;
extern uint8_t arena[2 * PAGE], snapshot[];
extern void run_native(void);
extern uint64_t read_xcr0(void);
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

static void inputs(uint8_t data[PAGE])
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
        for (unsigned k = 0; k < 8; ++k)
            initial.ymm[i].d[k] = random64() % 4 ? random64() : PICK(fp);
    }
    initial.gpr[RSP] = (uintptr_t)arena + PAGE - 128;
    for (unsigned i = 0; i < PAGE; i += 8) {
        uint64_t v = random64();
        memcpy(data + i, &v, sizeof v);
    }
}

typedef struct {
    uint8_t code[320]; /* Includes room for all eight prefix-search groups. */
    uint8_t expected[320]; /* op+1 at instruction starts, zero elsewhere */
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
#define FORM(op) {XV_##op, op, V##op}
        FORM(PADDD), FORM(PADDQ), FORM(PXOR), FORM(PAND), FORM(POR), FORM(PCMPEQB),
        FORM(PMOVMSKB), FORM(ADDPS), FORM(MULPS), FORM(MOVDQU),
        {XV_MOVDQU_ST, MOVDQU, VMOVDQU}, FORM(PMADDWD), FORM(PSHUFD)
#undef FORM
    };
    unsigned src = random64() % 16, dst = random64() % 16;
    unsigned i = random64() % LENGTH(forms);
    enum XVec enc = forms[i].encoding;
    unsigned left = enc & XV_TWO ? 0 : vl ? random64() % 16 : dst;
    unsigned imm = enc & XV_IMM ? random64() & 255 : 0;
    PUT(vl ? forms[i].vex : forms[i].legacy, x_vec(c, enc, vl, dst, left, xr(src), imm));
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
    switch (index % 16) {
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
        static const struct { enum XShift enc; enum X86Op op; } shift[] = {
            {X_ROL, ROL}, {X_ROR, ROR}, {X_SHL, SHL}, {X_SHR, SHR}, {X_SAR, SAR}
        };
        static const enum X86Op unary[] = {INC, DEC, NOT, NEG};
        unsigned u = random64() % LENGTH(unary), j = random64() % LENGTH(shift);
        int counts[] = {X_CL, 1, (uint8_t)sample()};
        PUT(unary[u], x_unary(c, u, w, xr(r)));
        PUT(shift[j].op, x_shift(c, shift[j].enc, w, xr(r), PICK(counts)));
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
        unsigned vl = (index % 16 - 10) * 128;
        for (unsigned i = 0; i < 4; ++i) vector_op(s, c, vl);
        if (vl == 256) {
            PUT(VPMULLD, x_vec(c, XV_VPMULLD, 256, 8, r, xr(t), 0));
            PUT(VEXTRACTI128, x_vec(c, XV_VEXTRACTI128, 256, 8, 0, xr(9), random64() & 1));
        }
        PUT(vl ? VMOVD : MOVD, x_movd(c, vl != 0, 32, r, xr(t), 1));
        break;
    }
    case 13:
        g[RDI] = (uintptr_t)arena + 1 + random64() % 3600;
        PUT(MOVDQU, x_vec(c, XV_MOVDQU, 0, 8, 0, xm(X_DI, 0), 0));
        PUT(MOVDQU, x_vec(c, XV_MOVDQU_ST, 0, 8, 0, xm(X_DI, 16), 0));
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
    if (extended_state && (memcmp(actual.k, c->k, sizeof c->k) ||
                           memcmp(actual.upper, c->upper, sizeof c->upper)))
        fail(index, s, "mask or upper ZMM");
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
    switch (index % 16) {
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

static int replay(unsigned index, Sequence *s, const uint8_t *data, int native)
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
    if (native) {
        run_native();
        compare(index, s);
        operands(index, s, data);
    }
    return x.defined == STATUS;
}

static int check(unsigned index, Sequence *s, const uint8_t *data)
{
    return replay(index, s, data, 1);
}

/* R13 needs a displacement even for +0; R12 is a real SIB index only
   with REX.X. Keep a copy of each intermediate for the operand oracle. */
static void indexed_edges(uint64_t base)
{
    static const int disp[] = {-129, -128, -1, 0, 127, 128};
    static const int imm[] = {INT32_MIN, -129, -128, 127, 128, INT32_MAX};
    static const int count[] = {0, 1, 31, 32, 63, 64, 65, 255};
    uint8_t data[PAGE];
    memset(data, 0xa5, sizeof data);
    initial.gpr[R13] = base + 512;
    initial.gpr[R12] = 3;
    initial.gpr[R10] = 0;
    for (unsigned w = 8; w <= 32; w *= 2) {
        uint64_t sign = UINT64_C(1) << (w - 1);
        for (unsigned i = 0; i < LENGTH(disp); ++i) {
            unsigned scale = 1u << (i % 4);
            size_t off = 512 + 3 * scale + disp[i];
            for (unsigned j = 0; j < LENGTH(imm); ++j) {
                uint64_t raw = sign - (j & 1), value = (raw ^ sign) - sign;
                memcpy(data + off, &raw, w / 8);
                for (unsigned k = 0; k < LENGTH(count); ++k) {
                    Sequence seq = {0}, *s = &seq;
                    XCode out = x_init(s->code, sizeof s->code, NULL, 0), *c = &out;
                    XRM address = xs(X_R13, X_R12, scale, disp[i]);
                    PUT(MOVSX, x_extend(c, 1, 64, X_R8, w, address));
                    unsigned bytes = (w == 32 ? 4 : 5) +
                                     (disp[i] >= -128 && disp[i] < 128 ? 1 : 4);
                    if (c->n != bytes) fail(i, s, "SIB displacement size");
                    PUT(MOV, x_alu(c, X_MOV, 64, X_R9, xr(X_R8), 0));
                    bytes = c->n;
                    PUT(ADD, x_imm(c, X_ADD, 64, xr(X_R9), imm[j]));
                    if (c->n - bytes != (imm[j] >= -128 && imm[j] < 128 ? 4u : 7u))
                        fail(j, s, "sign-extended immediate size");
                    PUT(MOV, x_alu(c, X_MOV, 64, X_R11, xr(X_R9), 0));
                    PUT(SAR, x_shift(c, X_SAR, 64, xr(X_R11), count[k]));
                    PUT(ADC, x_imm(c, X_ADC, 64, xr(X_R10), 0));
                    s->n = c->n;
                    uint64_t sum = value + imm[j], n = count[k] % 64;
                    uint64_t shifted = sum >> 63 ? ~(~sum >> n) : sum >> n;
                    uint64_t carry = n ? (sum >> (n - 1)) & 1 : sum < value;
                    if (!check(0, s, data) || actual.gpr[R8] != value ||
                        actual.gpr[R9] != sum || actual.gpr[R11] != shifted ||
                        actual.gpr[R10] != carry)
                        fail(k, s, "indexed extension / add / sar / adc");
                }
            }
        }
    }
}

/* Probe both ModR/M directions. The destination merges narrow results,
   but a write to a 32-bit register clears its high half. */
static unsigned carry_edges(void)
{
    static const uint64_t edge[] = {
        0, 1, 15, 16, 0x55aa55aa55aa55aa, 0xaa55aa55aa55aa55,
        INT8_MAX, INT8_MIN, INT16_MAX, INT16_MIN, INT32_MAX, INT32_MIN,
        INT64_MAX, INT64_MIN, -2, -1
    };
    const uint8_t data[PAGE] = {0};
    unsigned tested = 0;
    for (unsigned w = 8; w <= 64; w *= 2) {
        uint64_t mask = UINT64_MAX >> (64 - w), sign = UINT64_C(1) << (w - 1);
        for (unsigned i = 0; i < LENGTH(edge); ++i) {
            for (unsigned j = 0; j < LENGTH(edge); ++j) {
                initial.gpr[R8] = edge[i];
                initial.gpr[R9] = edge[j];
                uint64_t a = edge[i] & mask, b = edge[j] & mask;
                for (unsigned mode = 0; mode < 8; ++mode) {
                    unsigned carry = mode & 1, sub = mode & 2, store = mode >> 2;
                    initial.rflags = 0x202 | (STATUS & ~CF) | carry;
                    Sequence seq = {0}, *s = &seq;
                    XCode out = x_init(s->code, sizeof s->code, NULL, 0), *c = &out;
                    PUT(sub ? SBB : ADC, x_alu(c, sub ? X_SBB : X_ADC, w,
                        store ? X_R9 : X_R8, xr(store ? X_R8 : X_R9), store));
                    s->n = c->n;
                    uint64_t z = (sub ? a - b - carry : a + b + carry) & mask;
                    uint64_t result = z | (w < 32 ? edge[i] & ~mask : 0);
                    int cf = sub ? a < b || (carry && a == b)
                                 : a > mask - b || (carry && a == mask - b);
                    int af = sub ? (a & 15) < (b & 15) + carry
                                 : (a & 15) + (b & 15) + carry > 15;
                    int ov = !!(a & sign) != !!(z & sign) &&
                             (!!(a & sign) != !!(b & sign)) == !!sub;
                    unsigned parity = 1;
                    for (unsigned bit = 0; bit < 8; ++bit) parity ^= (z >> bit) & 1;
                    unsigned flags = cf * CF | parity * PF | af * AF | (z == 0) * ZF |
                                     !!(z & sign) * SF | ov * OF;
                    if (!check(0, s, data) || actual.gpr[R8] != result ||
                        actual.gpr[R9] != edge[j] || (actual.rflags & STATUS) != flags)
                        fail(tested, s, "ADC/SBB operand width or flags");
                    ++tested;
                }
            }
        }
    }
    return tested;
}

/* Exhaust every shuffle immediate before a signed pairwise dot product.
   INT16_MIN squared twice is the one positive sum outside int32_t. */
static unsigned shuffle_edges(void)
{
    const uint8_t data[PAGE] = {0};
    Vector words = {.w = {INT16_MIN, INT16_MIN, 1, -2, 255, 1024, INT16_MAX, -5,
                          -1, 0, INT16_MIN, 7, 31, 127, 1023, -4096}};
    Vector weights = {.w = {INT16_MIN, INT16_MIN, -1, -3, 1, 5, -256, INT16_MAX,
                            512, -512, 9, -11, 8192, 9, -3, 127}};
    initial.ymm[14] = words;
    initial.ymm[13] = weights;
    memset(&initial.ymm[9], 0xa5, sizeof(Vector));
    memset(&initial.ymm[11], 0x5a, sizeof(Vector));
    initial.rflags = 0x202 | CF | ZF | OF;
    unsigned tested = 0;
    for (unsigned vl = 0; vl <= 256; vl += 128) {
        for (unsigned imm = 0; imm < 256; ++imm) {
            Sequence seq = {0}, *s = &seq;
            XCode out = x_init(s->code, sizeof s->code, NULL, 0), *c = &out;
            PUT(vl ? VPSHUFD : PSHUFD, x_vec(c, XV_PSHUFD, vl, 9, 0, xr(14), imm));
            PUT(vl ? VMOVDQU : MOVDQU, x_vec(c, XV_MOVDQU, vl, 11, 0, xr(9), 0));
            PUT(vl ? VPMADDWD : PMADDWD, x_vec(c, XV_PMADDWD, vl, 9, 9, xr(13), 0));
            PUT(vl ? VPMOVMSKB : PMOVMSKB,
                x_vec(c, XV_PMOVMSKB, vl, X_R8, 0, xr(9), 0));
            s->n = c->n;
            Vector perm = {0}, result = {0};
            if (!vl) { perm = initial.ymm[11]; result = initial.ymm[9]; }
            unsigned lanes = vl == 256 ? 8 : 4;
            for (unsigned i = 0; i < lanes; ++i) {
                unsigned src = 4 * (i / 4) + ((imm >> (2 * (i % 4))) & 3);
                perm.d[i] = words.d[src];
                int64_t a = words.w[2 * src], b = words.w[2 * src + 1];
                result.d[i] = (uint32_t)(a * weights.w[2 * i] + b * weights.w[2 * i + 1]);
            }
            uint64_t mask = 0;
            for (unsigned i = 4 * lanes; i; --i)
                mask = 2 * mask + (result.b[i - 1] >= 128);
            if (!check(0, s, data) || actual.gpr[R8] != mask ||
                memcmp(&actual.ymm[11], &perm, sizeof perm) ||
                memcmp(&actual.ymm[9], &result, sizeof result) ||
                actual.rflags != initial.rflags)
                fail(tested, s, "shuffle / dot product / byte mask");
            ++tested;
        }
    }
    return tested;
}

/* Additional fixed, bounded inputs. Do not advance the random suite's seed. */
static void fixed_cases(uint64_t base)
{
    uint8_t data[PAGE] = {0};
    initial.gpr[RSP] = base + PAGE - 128;
    initial.rflags = 0x202 | ZF;
    initial.mxcsr = 0x1f80;
    initial.gpr[RBP] = base + PAGE - 24;
    Sequence frame = {.code = {0xc9}, .expected = {LEAVE + 1}, .n = 1};
    if (!check(0, &frame, data) || actual.gpr[RSP] != base + PAGE - 16 || actual.gpr[RBP])
        fail(0, &frame, "frame return");

    for (unsigned bit = 0; bit < 128; ++bit) {
        initial.gpr[RAX] = bit;
        initial.gpr[RCX] = UINT64_C(0x85b4397ac6520fde);
        Sequence s = {.code = {0x48,0x0f,0xa3,0xc1}, .expected = {BT + 1}, .n = 4};
        check(0, &s, data);
        if ((actual.rflags & CF) != ((initial.gpr[RCX] >> (bit % 64)) & 1))
            fail(bit, &s, "bit index");
        define_flags(&s);
        if (!check(0, &s, data)) fail(bit, &s, "bit flags");
    }

    /* Lisp0 compares whole words, then remaining bytes. A differing byte
       just past the end must never affect a successful equality result. */
    for (unsigned n = 0; n <= 32; ++n) {
        for (unsigned at = 0; at <= n; ++at) {
            memset(data, 0x5a, sizeof data);
            data[67 + at] ^= 1;
            initial.gpr[RSI] = base + 1;
            initial.gpr[RDI] = base + 67;
            initial.gpr[RCX] = initial.gpr[RDX] = n;
            Sequence s = {
                .code = {0x48,0xc1,0xe9,3, 0xf3,0x48,0xa7, 0x75,7,
                         0x88,0xd1, 0x80,0xe1,7, 0xf3,0xa6},
                .expected = {[0] = SHR + 1, [4] = CMPS + 1, [7] = JCC + 1,
                             [9] = MOV + 1, [11] = AND + 1, [14] = CMPS + 1},
                .n = 16
            };
            int complete = check(0, &s, data);
            unsigned used = at < n - n % 8 ? (at / 8 + 1) * 8 : at + (at < n);
            if (!!(actual.rflags & ZF) != (at == n) ||
                actual.gpr[RSI] != initial.gpr[RSI] + used ||
                actual.gpr[RDI] != initial.gpr[RDI] + used)
                fail(n, &s, "word and byte tail");
            if (!complete) {
                define_flags(&s);
                if (!check(0, &s, data)) fail(n, &s, "string flags");
            }
        }
    }
}

/* Exercise the BMI2 target independently of the compiler's usual CL
   shifts. No flags change, and 32-bit results clear the high half. */
static void shift_edges(int native)
{
    const uint8_t data[PAGE] = {0x80,0xab,0xcd,0xef};
    initial.gpr[RAX] = (uintptr_t)arena;
    initial.gpr[R13] = UINT64_C(0x8123456789abcdef);
    for (unsigned w = 32; w <= 64; w *= 2) {
        uint64_t mask = UINT64_MAX >> (64 - w), v = initial.gpr[R13] & mask;
        for (unsigned count = 0; count < 256; ++count) {
            Sequence seq = {0}, *s = &seq;
            XCode out = x_init(s->code, sizeof s->code, NULL, 0), *c = &out;
            initial.gpr[R10] = count;
            PUT(SHLX, x_bmi_shift(c, X_SHL, w, X_R15, xr(X_R13), X_R10));
            PUT(SHRX, x_bmi_shift(c, X_SHR, w, X_R8, xr(X_R13), X_R10));
            PUT(SARX, x_bmi_shift(c, X_SAR, w, X_DI, xr(X_R13), X_R10));
            s->n = c->n;
            unsigned n = count % w;
            if (!replay(0, s, data, native) ||
                x.cpu.gpr[R15] != ((v << n) & mask) || x.cpu.gpr[R8] != v >> n ||
                x.cpu.gpr[RDI] != (mask ^ ((mask ^ v) >> n)) || x.cpu.rflags != initial.rflags)
                fail(count, s, "BMI2 shift");
        }
    }
    /* be32, then the packed subtract forms emitted by x64.simd. The
       three-byte VEX is intentional even with a low final operand. */
    Sequence seq = {
        .code = {0x8b,0, 0x0f,0xc8, 0x66,0x45,0x0f,0xfa,0xc1, 0xc4,0x61,0x0d,0xfa,0xff},
        .expected = {[0] = MOV + 1, [2] = BSWAP + 1, [4] = PSUBD + 1, [9] = VPSUBD + 1},
        .n = 14
    };
    for (unsigned i = 0; i < 16; ++i)
        for (unsigned j = 0; j < 8; ++j) initial.ymm[i].d[j] = (i + 1) * (j + 17);
    if (!check(0, &seq, data) || actual.gpr[RAX] != 0x80abcdef) fail(0, &seq, "be32");
    for (unsigned i = 0; i < 8; ++i)
        if (actual.ymm[15].d[i] != 7 * (i + 17) ||
            actual.ymm[8].d[i] != (i < 4 ? 0u - (i + 17) : 9 * (i + 17)))
            fail(i, &seq, "packed subtraction");
}

/* Signed dividend setup and the cyclic-copy fast path in direct.blade. */
static unsigned scalar_paths(uint64_t base)
{
    static const int64_t edge[] = {
        INT64_MIN, INT32_MIN - INT64_C(1), INT32_MIN, -129, -128, -1, 0, 1, 127,
        128, INT32_MAX, INT32_MAX + INT64_C(1), UINT32_MAX, INT64_MAX
    };
    uint8_t data[PAGE], want[PAGE];
    for (unsigned i = 0; i < PAGE; ++i) data[i] = i;
    unsigned tested = 0;
    for (unsigned i = 0; i < LENGTH(edge); ++i) {
        int64_t a = edge[i];
        for (int divisor = -3; divisor <= 3; ++divisor) {
            if (!divisor || (divisor == -1 && a == INT64_MIN)) continue;
            Sequence seq = {0}, *s = &seq;
            XCode out = x_init(s->code, sizeof s->code, NULL, 0), *c = &out;
            initial.gpr[RAX] = divisor;
            PUT(MOV, x_imm(c, X_MOV, 64, xr(X_CX), a));
            if (c->n != (a < INT32_MIN || a > INT32_MAX ? 10u : 7u))
                fail(i, s, "sign-extended MOV size");
            PUT(XCHG, x_put(c, 0x9148, 2));
            PUT(CDQ, x_simple(c, X_CQO));
            PUT(IDIV, x_unary(c, X_IDIV, 64, xr(X_CX)));
            s->n = c->n;
            if (check(0, s, data) || actual.gpr[RAX] != (uint64_t)(a / divisor) ||
                actual.gpr[RDX] != (uint64_t)(a % divisor)) fail(i, s, "signed division");
            define_flags(s);
            if (!check(0, s, data)) fail(i, s, "division flags");
            ++tested;
        }
    }
    for (unsigned n = 0; n <= 65; ++n) {
        for (unsigned mode = 0; mode < 3; ++mode) {
            Sequence seq = {0}, *s = &seq;
            XCode out = x_init(s->code, sizeof s->code, NULL, 0), *c = &out;
            unsigned src = 128, dst = mode ? 131 : 125;
            initial.gpr[RSI] = base + src;
            initial.gpr[RDI] = base + dst;
            initial.gpr[RCX] = n;
            initial.gpr[RAX] = 0x123456ab;
            memcpy(want, data, PAGE);
            for (unsigned j = 0; j < n; ++j) want[dst + j] = mode == 2 ? 0xab : want[src + j];
            PUT(mode == 2 ? STOSB : MOVSB, x_simple(c, mode == 2 ? X_STOSB : X_MOVSB));
            s->n = c->n;
            if (!check(0, s, data) || actual.gpr[RCX] || actual.gpr[RDI] != base + dst + n ||
                actual.gpr[RSI] != base + src + (mode == 2 ? 0 : n) || memcmp(arena, want, PAGE))
                fail(n, s, "byte copy or fill");
            ++tested;
        }
    }
    return tested;
}

/* first-ge-code reverses unsigned order with XOR 0x7fffffff. Overlap the
   last four keys for nonmultiples of four, then clamp by the live count. */
static unsigned prefix_search(uint64_t base)
{
    static const uint32_t keys[] = {0, 1, INT32_MAX, 0x80000000, UINT32_MAX};
    uint8_t data[PAGE] = {0};
    initial.gpr[RSI] = base;
    unsigned tested = 0;
    for (unsigned cap = 4; cap <= 30; ++cap) {
        Sequence seq = {0}, *s = &seq;
        XCode out = x_init(s->code, sizeof s->code, NULL, 0), *c = &out;
        PUT(MOV, x_alu(c, X_MOV, 32, X_DI, xm(X_SI, 96), 0));
        PUT(XOR, x_imm(c, X_XOR, 32, xr(X_CX), INT32_MAX));
        PUT(MOVD, x_movd(c, 0, 32, 0, xr(X_CX), 0));
        PUT(PSHUFD, x_vec(c, XV_PSHUFD, 0, 0, 0, xr(0), 0));
        PUT(PCMPEQD, x_vec(c, XV_PCMPEQD, 0, 1, 1, xr(1), 0));
        PUT(PSRLD, x_vshift(c, XV_PSRLD, 0, 1, 1, 1));
        PUT(MOV, x_imm(c, X_MOV, 32, xr(X_AX), 1u << cap));
        for (unsigned i = 0; i < cap; i += 4) {
            unsigned from = i + 4 > cap ? cap - 4 : i;
            PUT(MOVDQU, x_vec(c, XV_MOVDQU, 0, 2, 0, xm(X_SI, 112 + 4 * from), 0));
            PUT(PXOR, x_vec(c, XV_PXOR, 0, 2, 2, xr(1), 0));
            PUT(PCMPGTD, x_vec(c, XV_PCMPGTD, 0, 2, 2, xr(0), 0));
            PUT(MOVMSKPS, x_vec(c, XV_MOVMSKPS, 0, X_DX, 0, xr(2), 0));
            if (from) PUT(SHL, x_shift(c, X_SHL, 32, xr(X_DX), from));
            PUT(OR, x_alu(c, X_OR, 32, X_DX, xr(X_AX), 1));
        }
        PUT(NOT, x_unary(c, X_NOT, 32, xr(X_AX)));
        PUT(BSF, x_form(c, 0x1bc, 32, X_AX, 32, xr(X_AX), -1, 0, 0));
        PUT(CMP, x_alu(c, X_CMP, 32, X_DI, xr(X_AX), 1));
        PUT(CMOVCC, x_cmov(c, X_A, 32, X_AX, xr(X_DI)));
        PUT(CMP, x_imm(c, X_CMP, 32, xr(X_AX), cap));
        s->n = c->n;
        for (unsigned k = 0; k < LENGTH(keys); ++k) {
            initial.gpr[RCX] = keys[k];
            for (unsigned at = 0; at <= cap; ++at) {
                uint32_t count = at % 2 ? cap : cap - cap / 3;
                memcpy(data + 96, &count, 4);
                unsigned answer = count;
                for (unsigned i = 0; i < cap; ++i) {
                    uint32_t v = i < at ? 0 : i == at ? keys[k] : UINT32_MAX;
                    if (i < answer && v >= keys[k]) answer = i;
                    memcpy(data + 112 + i * 4, &v, 4);
                }
                if (!check(0, s, data) || actual.gpr[RAX] != answer)
                    fail(tested, s, "prefix search");
                ++tested;
            }
        }
    }
    return tested;
}

/* Two pairs of lane-local nibble tables, as in shuffle-loop. Branch over
   the five literals so the broadcasts have negative RIP displacements. */
static unsigned nibble_map(uint64_t base)
{
    uint8_t data[PAGE] = {0}, table[5][16];
    for (unsigned i = 0; i < 16; ++i) {
        table[0][i] = 15;
        for (unsigned j = 1; j <= 4; ++j) table[j][i] = (i + 17 * j) * (j + 19);
    }
    for (unsigned i = 0; i < 256; ++i) data[i] = i;
    initial.gpr[RSI] = base;
    initial.gpr[RDI] = base + 513;
    Sequence seq = {0}, *s = &seq;
    XFix fix;
    XLabel top = {0}, pool = {0};
    XCode out = x_init(s->code, sizeof s->code, &fix, 1), *c = &out;
    PUT(JMP, x_branch(c, X_JMP, &top, 0));
    x_bind(c, &pool);
    x_bytes(c, table, sizeof table);
    x_bind(c, &top);
    for (unsigned i = 0; i < 5; ++i)
        PUT(VBROADCASTI128, x_vec(c, XV_VBROADCASTI128, 256, i, 0, xip(&pool, 16 * i), 0));
    PUT(VMOVDQU, x_vec(c, XV_MOVDQU, 256, 5, 0, xs(X_SI, X_CX, 1, 0), 0));
    PUT(VPSRLW, x_vshift(c, XV_PSRLW, 256, 6, 5, 4));
    for (unsigned i = 5; i <= 6; ++i) PUT(VPAND, x_vec(c, XV_PAND, 256, i, i, xr(0), 0));
    for (unsigned i = 0; i < 4; ++i)
        PUT(VPSHUFB, x_vec(c, XV_VPSHUFB, 256, 7 + i, 1 + i, xr(5 + i % 2), 0));
    PUT(VPAND, x_vec(c, XV_PAND, 256, 7, 7, xr(8), 0));
    PUT(VPAND, x_vec(c, XV_PAND, 256, 9, 9, xr(10), 0));
    PUT(VPOR, x_vec(c, XV_POR, 256, 7, 7, xr(9), 0));
    PUT(VMOVDQU, x_vec(c, XV_MOVDQU_ST, 256, 7, 0, xs(X_DI, X_CX, 1, 0), 0));
    PUT(ADD, x_imm(c, X_ADD, 32, xr(X_CX), 32));
    if (!x_link(c)) abort();
    s->n = c->n;
    for (unsigned at = 0; at < 256; at += 32) {
        initial.gpr[RCX] = at;
        if (!check(0, s, data) || actual.gpr[RCX] != at + 32) fail(at, s, "lookup stride");
        for (unsigned i = at; i < at + 32; ++i) {
            unsigned lo = i % 16, hi = i / 16;
            unsigned value = (table[1][lo] & table[2][hi]) | (table[3][lo] & table[4][hi]);
            if (arena[513 + i] != value) fail(i, s, "nibble lookup");
        }
    }
    return 8;
}

/* Unlike the broadcast tables, make the two lanes different. Include
   zeroing controls, ignored control bits and saturating shift counts. */
static void shuffle_controls(void)
{
    uint8_t data[PAGE] = {0};
    for (unsigned i = 0; i < 32; ++i) initial.ymm[13].b[i] = i + 1;
    for (unsigned vl = 128; vl <= 256; vl *= 2) {
        for (unsigned count = 0; count < 256; ++count) {
            Sequence seq = {0}, *s = &seq;
            XCode out = x_init(s->code, sizeof s->code, NULL, 0), *c = &out;
            memset(&initial.ymm[14], count, sizeof(Vector));
            PUT(VPSHUFB, x_vec(c, XV_VPSHUFB, vl, 8, 13, xr(14), 0));
            PUT(VPSRLW, x_vshift(c, XV_PSRLW, vl, 15, 13, count));
            s->n = c->n;
            Vector perm = {0}, shifted = {0};
            for (unsigned i = 0; i < vl / 8; ++i)
                if (count < 128) perm.b[i] = (i / 16) * 16 + count % 16 + 1;
            for (unsigned i = 0; i < vl / 16; ++i)
                if (count < 16) shifted.w[i] = ((2 * i + 2) * 256 + 2 * i + 1) >> count;
            if (!check(0, s, data) || memcmp(&actual.ymm[8], &perm, sizeof perm) ||
                memcmp(&actual.ymm[15], &shifted, sizeof shifted))
                fail(count, s, "byte shuffle or packed shift");
        }
    }
}

/* Packed f32 product-loop. Exercise both high-register legacy operands
   and the VEX memory multiplier, with unaligned sum slots on each path. */
static void products(uint64_t base)
{
    uint8_t data[PAGE] = {0};
    float answer[8];
    for (unsigned i = 0; i < 8; ++i) {
        float a = i + 1, b = 8 - i, sum = 0.5f;
        memcpy(data + 1 + 4 * i, &a, 4);
        memcpy(data + 67 + 4 * i, &b, 4);
        memcpy(data + 129 + 4 * i, &sum, 4);
        answer[i] = a * b + sum;
    }
    initial.gpr[RSI] = base + 1;
    initial.gpr[RDI] = base + 67;
    initial.gpr[RAX] = base + 129;
    for (unsigned vl = 0; vl <= 256; vl += 128) {
        Sequence seq = {0}, *s = &seq;
        XCode out = x_init(s->code, sizeof s->code, NULL, 0), *c = &out;
        for (unsigned off = 0; off < 32; off += vl == 256 ? 32 : 16) {
            PUT(vl ? VMOVUPS : MOVUPS, x_vec(c, XV_MOVUPS, vl, 0, 0, xm(X_AX, off), 0));
            PUT(vl ? VMOVUPS : MOVUPS, x_vec(c, XV_MOVUPS, vl, 8, 0, xm(X_SI, off), 0));
            if (!vl) PUT(MOVUPS, x_vec(c, XV_MOVUPS, 0, 9, 0, xm(X_DI, off), 0));
            PUT(vl ? VMULPS : MULPS, x_vec(c, XV_MULPS, vl, 8, 8, vl ? xm(X_DI, off) : xr(9), 0));
            PUT(vl ? VADDPS : ADDPS, x_vec(c, XV_ADDPS, vl, 0, 0, xr(8), 0));
            PUT(vl ? VMOVUPS : MOVUPS, x_vec(c, XV_MOVUPS_ST, vl, 0, 0, xm(X_AX, off), 0));
        }
        s->n = c->n;
        if (!check(0, s, data) || memcmp(arena + 129, answer, 32)) fail(vl, s, "product");
    }
}

/* All 256 comparison masks crossed with every tail length. Model and
   oracle run even on AVX2-only hosts. A full vector uses KNOTW instead
   of the tail's masked comparison and XOR with its live-lane mask. */
static unsigned partition(uint64_t base, int native)
{
    uint8_t data[PAGE], want[PAGE];
    uint64_t pivot = UINT64_C(1) << 63;
    memset(data, 0xa5, PAGE);
    memcpy(data + 16, &pivot, 8);
    initial.gpr[RBP] = base;
    initial.gpr[RSI] = base + 255;
    initial.gpr[RDI] = base + 513;
    initial.gpr[R9] = base + 191;
    initial.gpr[R10] = base + 633;
    initial.gpr[R12] = 3;
    initial.gpr[R13] = base + 51;
    unsigned tested = 0;
    for (unsigned n = 0; n <= 8; ++n) {
        Sequence seq = {0}, *s = &seq;
        XCode out = x_init(s->code, sizeof s->code, NULL, 0), *c = &out;
        int tail = n < 8;
        unsigned z = n % 2 ? 15 : tail ? 3 : 2;
        XRM input = z == 15 ? xs(X_R13, X_R12, 4, 128) : tail ? xm(X_R9, 0) : xm(X_SI, -64);
        initial.gpr[RAX] = (1u << n) - 1;
        PUT(VPBROADCASTQ, x_zmem(c, X_BROADCASTQ, 0, 0, xm(X_BP, 16)));
        PUT(VMOVDQU64, x_zmem(c, X_LOADQ, z, 0, input));
        if (tail) PUT(KMOVW, x_kword(c, X_TO_K, 3, 0, X_AX));
        PUT(VPCMPUQ, x_cmplt_uq(c, 1, tail ? 3 : 0, z, 0));
        if (tail) PUT(KXORW, x_kword(c, X_KXORW, 2, 3, 1));
        else PUT(KNOTW, x_kword(c, X_KNOTW, 2, 0, 1));
        PUT(KMOVW, x_kword(c, X_FROM_K, X_AX, 0, 1));
        PUT(POPCNT, x_form(c, 0x9b8, 32, X_AX, 32, xr(X_AX), -1, 0, 0));
        PUT(VPCOMPRESSQ, x_zmem(c, X_COMPRESSQ, z, 1, xm(X_DI, 0)));
        PUT(VPCOMPRESSQ, x_zmem(c, X_COMPRESSQ, z, 2, xm(X_R10, 8)));
        PUT(LEA, x_lea(c, 64, X_DI, xs(X_DI, X_AX, 8, 0)));
        s->n = c->n;
        for (unsigned bits = 0; bits < 256; ++bits) {
            uint64_t lanes[8];
            for (unsigned i = 0; i < 8; ++i) lanes[i] = (bits >> i) & 1 ? i : pivot + i;
            memcpy(data + 191, lanes, sizeof lanes);
            memcpy(want, data, PAGE);
            unsigned left = 0, right = 0;
            for (unsigned i = 0; i < n; ++i) {
                unsigned dst = lanes[i] < pivot ? 513 + 8 * left++ : 641 + 8 * right++;
                memcpy(want + dst, lanes + i, 8);
            }
            unsigned active = initial.gpr[RAX];
            if (!replay(0, s, data, native) || x.cpu.gpr[RAX] != left ||
                x.cpu.gpr[RDI] != base + 513 + 8 * left || x.cpu.k[1] != (bits & active) ||
                x.cpu.k[2] != (tail ? active ^ (bits & active) : (uint16_t)~bits) ||
                (x.cpu.rflags & STATUS) != (left ? 0u : ZF) || memcmp(memory, want, PAGE))
                fail(tested, s, "partition");
            ++tested;
        }
    }
    return tested;
}

/* The compiler's entry stub probes leaf 7.0 and XCR0. Supply those values
   explicitly to the model. Only these two user-mode queries run natively. */
static int probes(void)
{
    uint8_t data[PAGE];
    unsigned *leaf = x.cpuid[7];
    __cpuid_count(7, 0, leaf[0], leaf[1], leaf[2], leaf[3]);
    inputs(data);
    initial.gpr[RAX] = 7;
    initial.gpr[RCX] = 0;
    Sequence id = {.code = {0x0f,0xa2}, .expected = {CPUID + 1}, .n = 2};
    check(0, &id, data);
    /* AVX2 is already a prerequisite of the native harness. */
    x.cpuid[1][2] = 1u << 27;
    x.xcr0 = read_xcr0();
    Sequence state = {.code = {0x0f,0x01,0xd0}, .expected = {XGETBV + 1}, .n = 3};
    check(0, &state, data);
    return !!(leaf[1] & (1u << 29));
}

/* Supplement, rather than perturb, the original deterministic stream.
   All generated data addresses remain in the middle of the RW page. */
static void emitted_paths(uint64_t base, unsigned count, int sha)
{
    for (unsigned i = 0; i < count; ++i) {
        uint8_t data[PAGE];
        inputs(data);
        Sequence buffer = {0}, *s = &buffer;
        XCode code = x_init(s->code, sizeof s->code, NULL, 0), *c = &code;
        int a = random64() % 16, b = random64() % 16, native = 1;
        initial.gpr[RDI] = base + 1024;
        XRM src = i & 8 ? xr(b) : xm(X_DI, 16 * (int)(i & 31));
        switch (i % 8) {
        case 0: case 1:
            PUT(MOVDQA, x_vec(c, XV_MOVDQA, 0, a, 0, src, 0));
            PUT(PSHUFB, x_vec(c, XV_PSHUFB, 0, a, a, xr(b), 0));
            PUT(PALIGNR, x_vec(c, XV_PALIGNR, 0, b, b, xr(a), (i >> 3) & 255));
            PUT(PBLENDW, x_vec(c, XV_PBLENDW, 0, a, a, xr(b), random64() & 255));
            break;
        case 2:
            PUT(SHA256MSG1, x_vec(c, XV_SHA256MSG1, 0, a, a, src, 0));
            PUT(SHA256MSG2, x_vec(c, XV_SHA256MSG2, 0, b, b, xr(a), 0));
            PUT(SHA256RNDS2, x_vec(c, XV_SHA256RNDS2, 0, a, a, xr(b), 0));
            native = sha;
            break;
        case 3: case 4:
            PUT(CVTSI2SS, x_cvtsi2ss(c, i & 16 ? 64 : 32, a, src));
            PUT(ADDSS, x_vec(c, XV_ADDSS, 0, b, b, xr(a), 0));
            PUT(DIVSS, x_vec(c, XV_DIVSS, 0, a, a, xr(b), 0));
            break;
        case 5:
            PUT(DIVSS, x_vec(c, XV_DIVSS, 0, a, a, src, 0));
            break;
        case 6:
            initial.gpr[RCX] = (i >> 3) % 33;
            initial.gpr[RSI] = base + 1024 + (int)(i % 17) - 8;
            if (i & 8) initial.rflags |= 1u << 10;
            PUT(LODSB, x_put(c, 0xac, 1));
            PUT(STOSB, x_put(c, 0xaa, 1));
            PUT(STOSQ, x_put(c, 0xab48, 2));
            if (i & 16) PUT(MOVSQ, x_put(c, 0xa548f3, 3));
            else PUT(STOSQ, x_put(c, 0xab48f3, 3));
            PUT(MOVSQ, x_put(c, 0xa548, 2));
            break;
        case 7:
            if (i & 8) {
                initial.gpr[RCX] = (i >> 4) % 65;
                if (i & 16) initial.rflags |= 1u << 10;
                data[1024 + (i & 16 ? -1 : 1) * (int)(i % 37)] = (uint8_t)initial.gpr[RAX];
                PUT(SCASB, x_put(c, 0xaef2, 2));
            } else {
                static const uint8_t exchanges[] = {0x91, 0x92, 0x93, 0x97};
                PUT(STC, x_put(c, 0xf9, 1));
                PUT(BTS, x_bts(c, 64, xm(X_DI, -1), (i >> 4) & 255));
                PUT(XCHG, x_put(c, PICK(exchanges), 1));
            }
            break;
        }
        s->n = c->n;
        /* No original-stream operand oracle applies to these groups. */
        unsigned index = 16 * (i + 1);
        if (!replay(index, s, data, native)) {
            define_flags(s);
            if (!replay(index, s, data, native)) fail(index, s, "undefined flags");
        }
        passed += native;
    }
}

/* A narrow compare selects an entire payload and writes its decision to
   a parallel byte array. Test all conditions at each displacement edge,
   with the two operands interpreted independently of the model flags. */
static unsigned indexed_select(uint64_t base)
{
    static const unsigned regs[][2] = {
        {RBP,RCX}, {R13,RCX}, {RBP,R12}, {R13,R12},
        {R12,RDI}, {R12,R10}, {RBX,R12}, {R8,R9}
    };
    static const int disp[] = {-256,-129,-128,-1,0,1,127,128};
    unsigned tested = 0;
    uint8_t data[PAGE], want[PAGE];
    memset(data, 0xa5, PAGE);
    initial.rflags = 0x202;
    initial.gpr[R15] = UINT64_C(0x55dd77bb33cc99ee);
    for (unsigned w = 8; w <= 64; w *= 2) {
        uint64_t sign = UINT64_C(1) << (w - 1), mask = sign + (sign - 1);
        const uint64_t pairs[][2] = {
            {0,0}, {0,1}, {mask,0}, {1,mask}, {sign,1}, {sign-1,mask},
            {sign-1,sign}, {sign,sign-1}
        };
        for (unsigned j = 0; j < LENGTH(pairs); ++j) {
            uint64_t a = pairs[j][0], b = pairs[j][1], d = (a - b) & mask;
            unsigned overflow = !!((a ^ b) & (a ^ d) & sign);
            unsigned even = 1;
            for (unsigned bit = 0; bit < 8; ++bit) even ^= (d >> bit) & 1;
            unsigned cond[] = {overflow,a < b,a == b,a <= b,!!(d & sign),even,
                               (a ^ sign) < (b ^ sign),(a ^ sign) <= (b ^ sign)};
            initial.gpr[R14] = a | ~mask;
            uint64_t payload = b | (UINT64_C(0xcafefeed65894000) & ~mask);
            for (unsigned i = 0; i < LENGTH(regs); ++i)
            for (unsigned scale = 1; scale <= 8; scale *= 2)
            for (unsigned k = 0; k < LENGTH(disp); ++k) {
                unsigned r = regs[i][0], index = regs[i][1];
                initial.gpr[r] = base + 512;
                initial.gpr[index] = 17;
                unsigned off = 512 + 17 * scale + disp[k];
                memcpy(data + off, &payload, sizeof payload);
                memcpy(want, data, PAGE);
                for (unsigned cc = 0; cc < 16; ++cc) {
                    Sequence seq = {0}, *s = &seq;
                    XCode out = x_init(s->code, sizeof s->code, NULL, 0), *c = &out;
                    XRM source = xs(r, index, scale, disp[k]);
                    PUT(CMP, x_alu(c, X_CMP, w, X_R14, source, 0));
                    PUT(CMOVCC, x_cmov(c, cc, 64, X_R15, source));
                    PUT(SETCC, x_set(c, cc, xs(r, index, scale, disp[k] + 1024)));
                    s->n = c->n;
                    unsigned take = cond[cc / 2] ^ (cc & 1);
                    want[off + 1024] = take;
                    uint64_t selected = take ? payload : initial.gpr[R15];
                    if (!check(0, s, data) || actual.gpr[R15] != selected ||
                        memcmp(arena, want, PAGE)) fail(tested, s, "indexed select");
                    ++tested;
                }
            }
        }
    }
    return tested;
}

/* Exercise 80/81/83 immediate choice and SIB displacement choice together.
   Read back the full slot, including untouched bytes above a narrow update.
   SETcc must see the update's flags across that intervening load. */
static unsigned indexed_updates(uint64_t base)
{
    static const struct { unsigned reg, index; int disp; } slot[] = {
        {RBP,R12,0}, {R13,RCX,0}, {R12,R8,-129}, {R8,R12,-128},
        {R13,R12,-1}, {RBX,RDI,1}, {RBP,RCX,127}, {R12,R9,128}
    };
    unsigned tested = 0;
    uint8_t data[PAGE], want[PAGE];
    memset(data, 0xa5, PAGE);
    initial.gpr[R14] = UINT64_C(0xabcd1234897654ff);
    for (unsigned w = 8; w <= 64; w *= 2) {
        uint64_t sign = UINT64_C(1) << (w - 1), mask = sign + (sign - 1);
        const uint64_t values[] = {0,1,15,16,sign-1,sign,sign+1,mask};
        int64_t limit = w == 16 ? INT64_C(1) << 15 : INT64_C(1) << 31;
        const int64_t bytes[] = {-128,-127,-1,0,1,15,16,126,127,254};
        const int64_t wide[] = {-limit,-129,-128,-127,-1,0,1,127,128,limit-1};
        _Static_assert(LENGTH(bytes) == LENGTH(wide), "immediate cases");
        for (unsigned sub = 0; sub < 2; ++sub)
        for (unsigned i = 0; i < LENGTH(values); ++i)
        for (unsigned j = 0; j < LENGTH(wide); ++j) {
            int64_t imm = w == 8 ? bytes[j] : wide[j];
            unsigned opcode = w == 8 ? 0x80 : (imm >= -128 && imm <= 127 ? 0x83 : 0x81);
            uint64_t a = values[i], b = (uint64_t)imm & mask;
            uint64_t z = (sub ? a - b : a + b) & mask;
            unsigned cf = sub ? a < b : a > mask - b;
            unsigned of = !!((a ^ z) & (sub ? a ^ b : ~(a ^ b)) & sign);
            unsigned sf = !!(z & sign), zf = !z, parity = 1;
            for (unsigned bit = 0; bit < 8; ++bit) parity ^= (z >> bit) & 1;
            unsigned cond[] = {of,cf,zf,cf | zf,sf,parity,sf ^ of,(sf ^ of) | zf};
            initial.rflags = 0x202 | (sub ? 0 : STATUS);
            for (unsigned k = 0; k < LENGTH(slot); ++k)
            for (unsigned scale = 1; scale <= 8; scale *= 2) {
                unsigned r = slot[k].reg, index = slot[k].index;
                initial.gpr[r] = base + 768;
                initial.gpr[index] = 23;
                unsigned off = 768 + 23 * scale + slot[k].disp;
                uint64_t high = UINT64_C(0xdecafbadbadc0fee) & ~mask;
                uint64_t before = high | a, after = high | z;
                memcpy(data + off, &before, 8);
                memcpy(want, data, PAGE);
                memcpy(want + off, &after, 8);
                for (unsigned cc = 0; cc < 16; ++cc) {
                    Sequence seq = {0}, *s = &seq;
                    XCode out = x_init(s->code, sizeof s->code, NULL, 0), *c = &out;
                    XRM cell = xs(r, index, scale, slot[k].disp);
                    PUT(sub ? SUB : ADD, x_imm(c, sub ? X_SUB : X_ADD, w, cell, imm));
                    PUT(MOV, x_alu(c, X_MOV, 64, X_R15, cell, 0));
                    PUT(SETCC, x_set(c, cc, xr(X_R14)));
                    s->n = c->n;
                    unsigned take = cond[cc / 2] ^ (cc & 1);
                    uint64_t decision = (initial.gpr[R14] & ~UINT64_C(255)) | take;
                    unsigned prefixes = (w == 16) + (w == 64 || r >= 8 || index >= 8);
                    if (s->code[prefixes] != opcode || !check(0, s, data) ||
                        actual.gpr[R14] != decision ||
                        actual.gpr[R15] != after || memcmp(arena, want, PAGE))
                        fail(tested, s, "indexed immediate update");
                    ++tested;
                }
            }
        }
    }
    return tested;
}

/* Use two different data words per encoding. The equality input checks
   the sign extension of the immediate. The second puts the subtraction
   on opposite sides of signed and unsigned comparison boundaries. */
static unsigned indexed_branches(uint64_t base)
{
    uint8_t data[PAGE];
    memset(data, 0x6b, sizeof data);
    unsigned tested = 0, taken[16] = {0};
    for (unsigned i = 0; i < BRANCH_CASES; ++i) {
        IndexedCase b;
        encode_branch(&b, i);
        Sequence seq = {.n = b.size};
        memcpy(seq.code, b.code, b.size);
        seq.expected[0] = CMP + 1;
        seq.expected[b.next] = JCC + 1;
        seq.expected[b.move] = MOV + 1;
        initial.gpr[b.reg] = base + 1024;
        initial.gpr[b.index] = 29;
        initial.gpr[R15] = UINT64_C(0xfedcba9876543210);
        unsigned off = 1024 + 29 * b.scale + b.disp;
        uint64_t sign = UINT64_C(1) << (b.width - 1), mask = sign + (sign - 1);
        uint64_t rhs = (uint64_t)b.imm & mask;
        for (unsigned alternate = 0; alternate < 2; ++alternate) {
            uint64_t lhs = alternate ? rhs ^ (sign | 1) : rhs;
            uint64_t diff = (lhs - rhs) & mask;
            unsigned overflow = !!((lhs ^ rhs) & (lhs ^ diff) & sign);
            unsigned even = 1;
            for (unsigned bit = 0; bit < 8; ++bit) even ^= (diff >> bit) & 1;
            unsigned cond[] = {overflow, lhs < rhs, lhs == rhs, lhs <= rhs,
                               !!(diff & sign), even, (lhs ^ sign) < (rhs ^ sign),
                               (lhs ^ sign) <= (rhs ^ sign)};
            unsigned skip = cond[b.cc / 2] ^ (b.cc & 1);
            initial.rflags = 0x202 | (alternate ? STATUS : 0);
            memcpy(data + off, &lhs, b.width / 8);
            if (!check(0, &seq, data) || memcmp(arena, data, PAGE) ||
                actual.gpr[R15] != (skip ? initial.gpr[R15] : FALLTHROUGH))
                fail(tested, &seq, "indexed branch");
            taken[b.cc] += skip;
            ++tested;
        }
    }
    for (unsigned cc = 0; cc < LENGTH(taken); ++cc)
        if (!taken[cc] || taken[cc] == tested / 16) abort();
    return tested;
}

static unsigned status_condition(unsigned cc, uint64_t z, uint64_t sign,
                                 unsigned cf, unsigned of)
{
    unsigned sf = !!(z & sign), zf = !z, even = 1;
    for (unsigned bit = 0; bit < 8; ++bit) even ^= (z >> bit) & 1;
    unsigned cond[] = {of,cf,zf,cf | zf,sf,even,sf ^ of,(sf ^ of) | zf};
    return cond[cc / 2] ^ (cc & 1);
}

static unsigned carry_condition(unsigned cc, unsigned sub, uint64_t lhs,
                                uint64_t rhs, unsigned in, uint64_t z, uint64_t sign)
{
    uint64_t mask = sign + (sign - 1);
    unsigned cf = sub ? lhs < rhs || (in && lhs == rhs)
                      : lhs > mask - rhs || (in && lhs == mask - rhs);
    unsigned of = !!((lhs ^ z) & (sub ? lhs ^ rhs : ~(lhs ^ rhs)) & sign);
    return status_condition(cc, z, sign, cf, of);
}

/* Choose the unadjusted result rather than an arbitrary input. Toggling
   CF then takes the same memory word across a known boundary. Check both
   the bytes changed by ADC/SBB and the flag byte written by SETcc. */
static unsigned indexed_carries(uint64_t base)
{
    uint8_t data[PAGE], want[PAGE];
    memset(data, 0xa5, PAGE);
    unsigned tested = 0, taken[16] = {0};
    for (unsigned i = 0; i < CARRY_CASES; ++i) {
        IndexedCase b;
        encode_carry(&b, i);
        unsigned sub = i & 1;
        Sequence seq = {.n = b.size};
        memcpy(seq.code, b.code, b.size);
        seq.expected[0] = (sub ? SBB : ADC) + 1;
        seq.expected[b.next] = SETCC + 1;
        initial.gpr[b.reg] = base + 512;
        initial.gpr[b.index] = 31;
        unsigned off = 512 + 31 * b.scale + b.disp;
        uint64_t sign = UINT64_C(1) << (b.width - 1), mask = sign + (sign - 1);
        uint64_t edges[] = {0, 1, 15, 16, sign-1, sign, sign+1, mask};
        uint64_t edge = edges[b.edge], rhs = (uint64_t)b.imm & mask;
        uint64_t lhs = (sub ? edge + rhs : edge - rhs) & mask;
        memcpy(data + off, &lhs, b.width / 8);
        memcpy(want, data, PAGE);
        for (unsigned in = 0; in < 2; ++in) {
            initial.rflags = 0x202 | (in ? STATUS : 0);
            uint64_t z = (sub ? edge - in : edge + in) & mask;
            memcpy(want + off, &z, b.width / 8);
            want[off + FLAG_SLOT] = carry_condition(b.cc, sub, lhs, rhs, in, z, sign);
            if (!check(0, &seq, data) || memcmp(arena, want, PAGE))
                fail(tested, &seq, "indexed carry");
            taken[b.cc] += want[off + FLAG_SLOT];
            ++tested;
        }
    }
    for (unsigned cc = 0; cc < LENGTH(taken); ++cc)
        if (!taken[cc] || taken[cc] == tested / 16) abort();
    return tested;
}

/* Chain two read-modify-writes. Check the final word and condition
   byte without relying on either the native or modeled flags. */
static unsigned unary_carries(uint64_t base, int shift)
{
    uint8_t data[PAGE], want[PAGE];
    memset(data, 0x96, PAGE);
    unsigned tested = 0, taken[4][16] = {{0}};
    unsigned cases = shift ? SHIFT_CARRY_CASES : UNARY_CASES;
    for (unsigned i = 0; i < cases; ++i) {
        IndexedCase b;
        if (shift) encode_shift_carry(&b, i);
        else encode_unary(&b, i);
        unsigned second = i & 2, sub = i & 1;
        Sequence seq = {.n = b.size};
        memcpy(seq.code, b.code, b.size);
        seq.expected[0] = (shift ? (second ? SHR : SHL) : (second ? NEG : NOT)) + 1;
        seq.expected[b.next] = (sub ? SBB : ADC) + 1;
        seq.expected[b.move] = SETCC + 1;
        initial.gpr[b.reg] = base + 512;
        initial.gpr[b.index] = 13;
        unsigned off = 512 + 13 * b.scale + b.disp;
        uint64_t sign = UINT64_C(1) << (b.width - 1), mask = sign + (sign - 1);
        uint64_t edges[] = {0, 1, 15, 16, sign-1, sign, sign+1, mask};
        uint64_t rhs = (uint64_t)b.imm & mask;
        for (unsigned in = 0; in < 2; ++in) {
            initial.rflags = 0x202 | (in ? STATUS : 0);
            uint64_t a = edges[b.edge], lhs;
            unsigned carry;
            if (shift) {
                /* Change only the discarded bit. The shifted value stays
                   fixed and the carry always differs from incoming CF. */
                uint64_t bit = second ? 1 : sign;
                carry = !in;
                a = (a & ~bit) | (carry ? bit : 0);
                lhs = second ? a / 2 : (a * 2) & mask;
            } else {
                a ^= in ? mask : 0;
                lhs = (second ? -a : ~a) & mask;
                carry = second ? a != 0 : in;
            }
            uint64_t z = (sub ? lhs - rhs - carry : lhs + rhs + carry) & mask;
            unsigned take = carry_condition(b.cc, sub, lhs, rhs, carry, z, sign);
            memcpy(data + off, &a, b.width / 8);
            memcpy(want, data, PAGE);
            memcpy(want + off, &z, b.width / 8);
            want[off + FLAG_SLOT] = take;
            if (!check(0, &seq, data) || memcmp(arena, want, PAGE))
                fail(tested, &seq, shift ? "shift carry chain" : "unary carry chain");
            taken[i & 3][b.cc] += take;
            ++tested;
        }
    }
    for (unsigned pair = 0; pair < 4; ++pair)
    for (unsigned cc = 0; cc < 16; ++cc)
        if (!taken[pair][cc] || taken[pair][cc] == tested / 64) abort();
    return tested;
}

/* SETcc preserves the carry and overwrites just the low byte. Derive
   both inputs to the final ADC or SBB from the original word. */
static unsigned condition_feedback(uint64_t base)
{
    uint8_t data[PAGE], want[PAGE];
    memset(data, 0xb6, PAGE);
    unsigned tested = 0, taken[4][16] = {{0}}, transfers[4] = {0};
    for (unsigned i = 0; i < FEEDBACK_CASES; ++i) {
        IndexedCase b;
        encode_feedback(&b, i);
        unsigned sub = i & 1, borrow = (i >> 1) & 1;
        Sequence seq = {.n = b.size};
        memcpy(seq.code, b.code, b.size);
        seq.expected[0] = (sub ? SUB : ADD) + 1;
        seq.expected[b.next] = SETCC + 1;
        seq.expected[b.move] = (borrow ? SBB : ADC) + 1;
        initial.gpr[b.reg] = base + 512;
        initial.gpr[b.index] = 11;
        unsigned off = 512 + 11 * b.scale + b.disp;
        uint64_t sign = UINT64_C(1) << (b.width - 1), mask = sign + (sign - 1);
        uint64_t edges[] = {0, 1, 15, 16, sign-1, sign, sign+1, mask};
        uint64_t rhs = (uint64_t)b.imm & mask, other = mask - rhs;
        for (unsigned in = 0; in < 2; ++in) {
            initial.rflags = 0x202 | (in ? STATUS : 0);
            uint64_t lhs = edges[b.edge] ^ (in ? mask : 0);
            uint64_t word = (sub ? lhs - rhs : lhs + rhs) & mask;
            unsigned carry = sub ? lhs < rhs : word < lhs;
            unsigned take = carry_condition(b.cc, sub, lhs, rhs, 0, word, sign);
            uint64_t mixed = (word & ~UINT64_C(255)) | take;
            uint64_t z = (borrow ? mixed - other - carry : mixed + other + carry) & mask;
            memcpy(data + off, &lhs, b.width / 8);
            memcpy(want, data, PAGE);
            memcpy(want + off, &z, b.width / 8);
            if (!check(0, &seq, data) || memcmp(arena, want, PAGE))
                fail(tested, &seq, "condition feedback");
            taken[i & 3][b.cc] += take;
            transfers[i & 3] |= 1u << (2 * in + carry);
            ++tested;
        }
    }
    for (unsigned pair = 0; pair < 4; ++pair) {
        if (transfers[pair] != 15) abort();
        for (unsigned cc = 0; cc < 16; ++cc)
            if (!taken[pair][cc] || taken[pair][cc] == tested / 64) abort();
    }
    return tested;
}

/* SETcc replaces one half of AX. A 32-bit write to EAX must clear
   the upper half of RAX even when AX sign-extends to a negative number. */
static unsigned byte_aliases(uint64_t base)
{
    uint8_t data[PAGE];
    memset(data, 0xa7, PAGE);
    unsigned tested = 0, taken[16] = {0};
    for (unsigned i = 0; i < ALIAS_CASES; ++i) {
        IndexedCase b;
        encode_alias(&b, i);
        Sequence seq = {.n = b.size};
        memcpy(seq.code, b.code, b.size);
        seq.expected[0] = CMP + 1;
        seq.expected[b.next] = SETCC + 1;
        seq.expected[b.move] = (i & 1 ? MOVSX : MOVZX) + 1;
        initial.gpr[b.reg] = base + 512;
        initial.gpr[b.index] = 17;
        unsigned off = 512 + 17 * b.scale + b.disp;
        uint64_t sign = UINT64_C(1) << (b.width - 1), mask = sign + (sign - 1);
        uint64_t rhs = (uint64_t)b.imm & mask;
        for (unsigned alt = 0; alt < 2; ++alt) {
            uint64_t lhs = alt ? rhs ^ (sign | 1) : rhs;
            unsigned take = carry_condition(b.cc, 1, lhs, rhs, 0, (lhs - rhs) & mask, sign);
            uint32_t word = alt ? 0x80fe : 0x7f81;
            initial.gpr[RAX] = UINT64_C(0xdeadbeefcafe0000) | word;
            initial.rflags = 0x202 | (alt ? STATUS : 0);
            if (b.high) word = (word & 255) | (take << 8);
            else word = (word & 0xff00) | take;
            if ((i & 1) && (word & 0x8000)) word |= 0xffff0000u;
            memcpy(data + off, &lhs, b.width / 8);
            if (!check(0, &seq, data) || memcmp(arena, data, PAGE) || actual.gpr[RAX] != word)
                fail(tested, &seq, "byte alias");
            taken[b.cc] += take;
            ++tested;
        }
    }
    for (unsigned cc = 0; cc < LENGTH(taken); ++cc)
        if (!taken[cc] || taken[cc] == tested / 16) abort();
    return tested;
}

/* Start CF opposite the comparison's borrow. Check the arithmetic result,
   the preserved source byte and the condition stored away from the input. */
static unsigned byte_carries(uint64_t base)
{
    static const uint8_t edges[] = {0,1,15,16,127,128,129,255};
    uint8_t data[PAGE], want[PAGE];
    memset(data, 0xbc, PAGE);
    unsigned tested = 0, taken[4][16] = {{0}};
    for (unsigned i = 0; i < BYTE_CARRY_CASES; ++i) {
        IndexedCase b;
        encode_byte_carry(&b, i);
        unsigned sub = i & 1, shift = b.high * 8;
        Sequence seq = {.n = b.size};
        memcpy(seq.code, b.code, b.size);
        seq.expected[0] = CMP + 1;
        seq.expected[b.next] = (sub ? SBB : ADC) + 1;
        seq.expected[b.move] = SETCC + 1;
        initial.gpr[b.reg] = base + 512;
        initial.gpr[b.index] = 23;
        unsigned off = 512 + 23 * b.scale + b.disp;
        uint64_t mask = UINT64_MAX >> (64 - b.width);
        uint64_t threshold = (uint64_t)b.imm & mask;
        unsigned rhs = (uint8_t)b.imm;
        uint64_t saved = UINT64_C(0xa55af00dcafe0000) | (rhs << (8 - shift));
        for (unsigned alt = 0; alt < 2; ++alt) {
            unsigned lhs = edges[b.edge] ^ (alt ? 255u : 0u);
            initial.gpr[RAX] = saved | (lhs << shift);
            uint64_t probe = alt ? (threshold - 1) & mask : threshold;
            unsigned borrow = probe < threshold;
            initial.rflags = 0x202 | (borrow ? 0 : STATUS);
            unsigned z = (sub ? lhs - rhs - borrow : lhs + rhs + borrow) & 255;
            unsigned take = carry_condition(b.cc, sub, lhs, rhs, borrow, z, 128);
            memcpy(data + off, &probe, b.width / 8);
            memcpy(want, data, PAGE);
            want[off + FLAG_SLOT] = take;
            if (!check(0, &seq, data) || memcmp(arena, want, PAGE) ||
                actual.gpr[RAX] != (saved | (z << shift)))
                fail(tested, &seq, "byte carry");
            taken[i & 3][b.cc] += take;
            ++tested;
        }
    }
    for (unsigned pair = 0; pair < 4; ++pair)
    for (unsigned cc = 0; cc < 16; ++cc)
        if (!taken[pair][cc] || taken[pair][cc] == tested / 64) abort();
    return tested;
}

/* Infer carry or borrow from wraparound of the low word. The result
   can equal the original even with a carry when adding or subtracting
   all ones plus CF. Aim the upper word at a known flag boundary. */
static unsigned limb_carries(uint64_t base)
{
    uint8_t data[PAGE], want[PAGE];
    memset(data, 0x6d, PAGE);
    unsigned tested = 0, taken[4][16] = {{0}}, transfers[4] = {0};
    for (unsigned i = 0; i < LIMB_CASES; ++i) {
        IndexedCase b;
        encode_limbs(&b, i);
        unsigned low = i & 1, high = (i >> 1) & 1, bytes = b.width / 8;
        Sequence seq = {.n = b.size};
        memcpy(seq.code, b.code, b.size);
        seq.expected[0] = (low ? SBB : ADC) + 1;
        seq.expected[b.next] = (high ? SBB : ADC) + 1;
        seq.expected[b.move] = SETCC + 1;
        initial.gpr[b.reg] = base + 512;
        initial.gpr[b.index] = 17;
        unsigned off = 512 + 17 * b.scale + b.disp;
        uint64_t sign = UINT64_C(1) << (b.width - 1), mask = sign + (sign - 1);
        uint64_t edges[] = {0, 1, 15, 16, sign-1, sign, sign+1, mask};
        uint64_t edge = edges[b.edge], lo = (uint64_t)b.imm & mask, hi = mask - lo;
        uint64_t upper = (high ? edge + hi : edge - hi) & mask;
        for (unsigned in = 0; in < 2; ++in) {
            initial.rflags = 0x202 | (in ? STATUS : 0);
            uint64_t lower = edge ^ (in ? mask : 0);
            uint64_t x = (low ? lower - lo - in : lower + lo + in) & mask;
            unsigned carry = x == lower ? in : low ? x > lower : x < lower;
            uint64_t y = (high ? edge - carry : edge + carry) & mask;
            memcpy(data + off, &lower, bytes);
            memcpy(data + off + bytes, &upper, bytes);
            memcpy(want, data, PAGE);
            memcpy(want + off, &x, bytes);
            memcpy(want + off + bytes, &y, bytes);
            want[off + FLAG_SLOT] = carry_condition(b.cc, high, upper, hi, carry, y, sign);
            if (!check(0, &seq, data) || memcmp(arena, want, PAGE))
                fail(tested, &seq, "adjacent carry");
            taken[i & 3][b.cc] += want[off + FLAG_SLOT];
            transfers[i & 3] |= 1u << (2 * in + carry);
            ++tested;
        }
    }
    for (unsigned pair = 0; pair < 4; ++pair) {
        if (transfers[pair] != 15) abort();
        for (unsigned cc = 0; cc < 16; ++cc)
            if (!taken[pair][cc] || taken[pair][cc] == tested / 64) abort();
    }
    return tested;
}

static unsigned step_condition(unsigned cc, unsigned dec, uint64_t a,
                               uint64_t z, uint64_t sign, unsigned cf)
{
    unsigned of = a == (dec ? sign : sign - 1);
    return status_condition(cc, z, sign, cf, of);
}

/* Choose the intermediate word so its high byte straddles the signed
   and unsigned step boundaries. Invert ADD or SUB to get the initial
   word. The second update changes only that byte, not the lower bytes
   or the carry from the first operation. */
static unsigned top_byte_flags(uint64_t base)
{
    static const uint8_t edges[] = {0,1,126,127,128,129,254,255};
    uint8_t data[PAGE], want[PAGE];
    memset(data, 0x5c, PAGE);
    unsigned tested = 0, taken[4][16] = {{0}}, flags[4] = {0};
    for (unsigned i = 0; i < TOP_BYTE_CASES; ++i) {
        IndexedCase b;
        encode_top_byte(&b, i);
        unsigned sub = i & 1, dec = (i >> 1) & 1, bytes = b.width / 8;
        Sequence seq = {.n = b.size};
        memcpy(seq.code, b.code, b.size);
        seq.expected[0] = (sub ? SUB : ADD) + 1;
        seq.expected[b.next] = (dec ? DEC : INC) + 1;
        seq.expected[b.move] = SETCC + 1;
        initial.gpr[b.reg] = base + 512;
        initial.gpr[b.index] = 21;
        unsigned off = 512 + 21 * b.scale + b.disp;
        uint64_t mask = UINT64_MAX >> (64 - b.width);
        uint64_t rhs = (uint64_t)b.imm & mask;
        uint64_t edge = (uint64_t)edges[b.edge] << (b.width - 8);
        edge |= UINT64_C(0x55aa55aa55aa55) & (mask >> 8);
        for (unsigned inverse = 0; inverse < 2; ++inverse) {
            initial.rflags = 0x202 | (inverse ? STATUS : 0);
            uint64_t word = edge ^ (inverse ? mask : 0);
            uint64_t lhs = (sub ? word + rhs : word - rhs) & mask;
            unsigned cf = sub ? lhs < rhs : word < lhs;
            uint8_t high = word >> (b.width - 8), z = dec ? high - 1 : high + 1;
            memcpy(data + off, &lhs, bytes);
            memcpy(want, data, PAGE);
            memcpy(want + off, &word, bytes);
            want[off + bytes - 1] = z;
            want[off + FLAG_SLOT] = step_condition(b.cc, dec, high, z, 128, cf);
            if (!check(0, &seq, data) || memcmp(arena, want, PAGE))
                fail(tested, &seq, "high-byte update");
            flags[i & 3] |= 1u << (2 * cf + !z);
            taken[i & 3][b.cc] += want[off + FLAG_SLOT];
            ++tested;
        }
    }
    for (unsigned pair = 0; pair < 4; ++pair) {
        if (flags[pair] != 15) abort();
        for (unsigned cc = 0; cc < 16; ++cc)
            if (!taken[pair][cc] || taken[pair][cc] == tested / 64) abort();
    }
    return tested;
}

/* Rotate toward either end of the word. The bit that leaves that end
   becomes CF, and OF records a change of sign. SETcc must still read
   sign, zero and parity from the word before the rotation. */
static unsigned rotated_flags(uint64_t base)
{
    uint8_t data[PAGE], want[PAGE];
    memset(data, 0x39, PAGE);
    unsigned tested = 0, taken[4][16] = {{0}}, flags[4] = {0};
    for (unsigned i = 0; i < ROTATE_CASES; ++i) {
        IndexedCase b;
        encode_rotate(&b, i);
        unsigned sub = i & 1, right = i & 2, bytes = b.width / 8;
        Sequence seq = {.n = b.size};
        memcpy(seq.code, b.code, b.size);
        seq.expected[0] = (sub ? SBB : ADC) + 1;
        seq.expected[b.next] = (right ? ROR : ROL) + 1;
        seq.expected[b.move] = SETCC + 1;
        initial.gpr[b.reg] = base + 512;
        initial.gpr[b.index] = 29;
        unsigned off = 512 + 29 * b.scale + b.disp;
        uint64_t sign = UINT64_C(1) << (b.width - 1), mask = sign + (sign - 1);
        uint64_t edges[] = {0, 1, sign/2, sign-1, sign, sign+1, mask-1, mask};
        uint64_t edge = edges[b.edge], rhs = (uint64_t)b.imm & mask;
        uint64_t lhs = (sub ? edge + rhs : edge - rhs) & mask;
        memcpy(data + off, &lhs, bytes);
        memcpy(want, data, PAGE);
        for (unsigned in = 0; in < 2; ++in) {
            initial.rflags = 0x202 | (in ? STATUS : 0);
            uint64_t word = (sub ? edge - in : edge + in) & mask;
            unsigned cf = right ? word & 1 : !!(word & sign);
            uint64_t z = right ? word / 2 + cf * sign : (2 * word + cf) & mask;
            unsigned of = !!((word ^ z) & sign);
            memcpy(want + off, &z, bytes);
            want[off + FLAG_SLOT] = status_condition(b.cc, word, sign, cf, of);
            if (!check(0, &seq, data) || memcmp(arena, want, PAGE))
                fail(tested, &seq, "rotated flags");
            flags[i & 3] |= 1u << (4 * in + 2 * cf + of);
            taken[i & 3][b.cc] += want[off + FLAG_SLOT];
            ++tested;
        }
    }
    for (unsigned pair = 0; pair < 4; ++pair) {
        if (flags[pair] != 255) abort();
        for (unsigned cc = 0; cc < 16; ++cc)
            if (!taken[pair][cc] || taken[pair][cc] == tested / 64) abort();
    }
    return tested;
}

/* Compare the signed and unsigned conditions after a partial flag write.
   For each encoding use both a boundary word and its bitwise complement. */
static unsigned partial_flags(uint64_t base)
{
    uint8_t data[PAGE], want[PAGE];
    memset(data, 0x5a, PAGE);
    unsigned tested = 0, taken[16] = {0};
    for (unsigned i = 0; i < PARTIAL_CASES; ++i) {
        IndexedCase b;
        encode_partial(&b, i);
        unsigned dec = i & 1;
        Sequence seq = {.n = b.size};
        memcpy(seq.code, b.code, b.size);
        seq.expected[0] = CMP + 1;
        seq.expected[b.next] = (dec ? DEC : INC) + 1;
        seq.expected[b.move] = SETCC + 1;
        initial.gpr[b.reg] = base + 512;
        initial.gpr[b.index] = 23;
        unsigned off = 512 + 23 * b.scale + b.disp;
        uint64_t sign = UINT64_C(1) << (b.width - 1), mask = sign + (sign - 1);
        uint64_t edges[] = {0, 1, 15, 16, 127, 255, sign - 1, sign + 1};
        for (unsigned inverse = 0; inverse < 2; ++inverse) {
            initial.rflags = 0x202 | (inverse ? STATUS : 0);
            uint64_t a = edges[b.edge] ^ (inverse ? mask : 0);
            uint64_t z = (dec ? a - 1 : a + 1) & mask;
            unsigned cf = a < ((uint64_t)b.imm & mask);
            memcpy(data + off, &a, b.width / 8);
            memcpy(want, data, PAGE);
            memcpy(want + off, &z, b.width / 8);
            want[off + FLAG_SLOT] = step_condition(b.cc, dec, a, z, sign, cf);
            if (!check(0, &seq, data) || memcmp(arena, want, PAGE))
                fail(tested, &seq, "indexed partial flags");
            taken[b.cc] += want[off + FLAG_SLOT];
            ++tested;
        }
    }
    for (unsigned cc = 0; cc < LENGTH(taken); ++cc)
        if (!taken[cc] || taken[cc] == tested / 16) abort();
    return tested;
}

/* ADD or SUB replaces a memory operand. CMOVcc must read the updated
   word without changing the flags consumed by the following SETcc. */
static unsigned updated_selects(uint64_t base)
{
    uint8_t data[PAGE], want[PAGE];
    memset(data, 0x39, PAGE);
    unsigned tested = 0, taken[16] = {0};
    for (unsigned i = 0; i < SELECT_CASES; ++i) {
        IndexedCase b;
        encode_select(&b, i);
        Sequence seq = {.n = b.size};
        memcpy(seq.code, b.code, b.size);
        unsigned sub = i & 1, dst = i & 2 ? R15 : RDX;
        seq.expected[0] = (sub ? SUB : ADD) + 1;
        seq.expected[b.next] = CMOVCC + 1;
        seq.expected[b.move] = SETCC + 1;
        initial.gpr[b.reg] = base + 512;
        initial.gpr[b.index] = 19;
        unsigned off = 512 + 19 * b.scale + b.disp;
        uint64_t sign = UINT64_C(1) << (b.width - 1), mask = sign + (sign - 1);
        uint64_t rhs = (uint64_t)b.imm & mask;
        uint64_t edges[] = {0, 1, 15, 16, 127, 255, sign - 1, sign + 1};
        for (unsigned inverse = 0; inverse < 2; ++inverse) {
            uint64_t z = edges[b.edge] ^ (inverse ? mask : 0);
            uint64_t a = (sub ? z + rhs : z - rhs) & mask;
            unsigned cf = sub ? a < rhs : a > z;
            unsigned of = !!((a ^ z) & (sub ? a ^ rhs : ~(a ^ rhs)) & sign);
            unsigned sf = !!(z & sign), zf = !z, even = 1;
            for (unsigned bit = 0; bit < 8; ++bit) even ^= (z >> bit) & 1;
            unsigned cond[] = {of,cf,zf,cf | zf,sf,even,sf ^ of,(sf ^ of) | zf};
            unsigned take = cond[b.cc / 2] ^ (b.cc & 1);
            /* A false 32-bit move still clears the upper half. A 16-bit
               move preserves the upper bits regardless of its condition. */
            uint64_t old = UINT64_C(0xcafefeed9abc1234);
            uint64_t selected = take ? (old & ~mask) | z : old;
            if (b.width == 32) selected &= mask;
            initial.gpr[dst] = old;
            initial.rflags = 0x202 | (inverse ? STATUS : 0);
            memcpy(data + off, &a, b.width / 8);
            memcpy(want, data, PAGE);
            memcpy(want + off, &z, b.width / 8);
            want[off + FLAG_SLOT] = take;
            if (!check(0, &seq, data) || memcmp(arena, want, PAGE) ||
                actual.gpr[dst] != selected) fail(tested, &seq, "updated select");
            taken[b.cc] += take;
            ++tested;
        }
    }
    for (unsigned cc = 0; cc < LENGTH(taken); ++cc)
        if (!taken[cc] || taken[cc] == tested / 16) abort();
    return tested;
}

/* BTS leaves only the pre-update bit in CF for CMOVB/CMOVAE. Check
   both the write and the read independently of the model, then compare
   the full machine state after CMP has replaced the undefined flags. */
static unsigned shifted_bits(uint64_t base)
{
    uint8_t data[PAGE], want[PAGE];
    memset(data, 0x6b, PAGE);
    unsigned tested = 0, taken[2] = {0};
    for (unsigned i = 0; i < SHIFT_BIT_CASES; ++i) {
        IndexedCase b;
        encode_shift_bit(&b, i);
        Sequence seq = {.n = b.size};
        memcpy(seq.code, b.code, b.size);
        seq.expected[0] = (b.shift == X_SHL ? SHL : b.shift == X_SHR ? SHR : SAR) + 1;
        seq.expected[b.next] = BTS + 1;
        seq.expected[b.move] = CMOVCC + 1;
        seq.expected[b.compare] = CMP + 1;
        initial.gpr[b.reg] = base + 512;
        initial.gpr[b.index] = 19;
        unsigned off = 512 + 19 * b.scale + b.disp;
        uint64_t mask = UINT64_MAX >> (64 - b.width);
        uint64_t bit = UINT64_C(1) << (b.bit % b.width);
        unsigned n = b.count & (b.width == 64 ? 63 : 31);
        for (unsigned inverse = 0; inverse < 2; ++inverse) {
            uint64_t a = (UINT64_C(0xa50f6996a50f6996) ^ (inverse ? mask : 0)) & mask;
            uint64_t z = a >> n;
            if (b.shift == X_SHL) z = (a << n) & mask;
            if (b.shift == X_SAR && (a >> (b.width - 1))) z = mask ^ ((a ^ mask) >> n);
            unsigned take = !!(z & bit) ^ (b.cc & 1);
            z |= bit;
            uint64_t old = UINT64_C(0x769e08ab9315f2c4);
            uint64_t selected = take ? (old & ~mask) | z : old;
            if (b.width == 32) selected &= mask;
            initial.gpr[R15] = old;
            initial.gpr[RDX] = old;
            initial.rflags = 0x202 | (inverse ? STATUS : 0);
            memcpy(data + off, &a, b.width / 8);
            memcpy(want, data, PAGE);
            memcpy(want + off, &z, b.width / 8);
            if (!check(0, &seq, data) || memcmp(arena, want, PAGE) ||
                actual.gpr[R15] != selected) fail(tested, &seq, "shifted bit select");
            taken[b.cc & 1] += take;
            ++tested;
        }
    }
    if (!taken[0] || !taken[1] || taken[0] + taken[1] != tested / 2) abort();
    return tested;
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
    extended_state = !!__builtin_cpu_supports("avx512f");
    memset(initial.upper, 0x59, sizeof initial.upper);
    memset(initial.k, 0xda, sizeof initial.k);
    fixed_cases(base);
    indexed_edges(base);
    unsigned carries = carry_edges();
    unsigned shuffles = shuffle_edges();
    unsigned scalars = scalar_paths(base), searches = prefix_search(base);
    int bmi2 = !!__builtin_cpu_supports("bmi2");
    int avx512 = extended_state && __builtin_cpu_supports("popcnt");
    unsigned maps = nibble_map(base), splits = partition(base, avx512);
    products(base);
    shuffle_controls();
    shift_edges(bmi2);
    for (unsigned i = 0; i < count; ++i) {
        Sequence seq = {0};
        uint8_t data[PAGE];
        inputs(data);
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
    int sha = probes();
    emitted_paths(base, count / 2, sha);
    unsigned selects = indexed_select(base);
    passed += selects;
    /* Keep the original differential corpus separately accountable. */
    unsigned extended = indexed_updates(base);
    if (extended != 327680) abort();
    unsigned branches = indexed_branches(base);
    if (branches != 2 * BRANCH_CASES) abort();
    unsigned updates = indexed_carries(base);
    if (updates != 2 * CARRY_CASES) abort();
    unsigned partial = partial_flags(base);
    if (partial != 2 * PARTIAL_CASES) abort();
    unsigned updated = updated_selects(base);
    if (updated != 2 * SELECT_CASES) abort();
    unsigned shifts = shifted_bits(base);
    if (shifts != 2 * SHIFT_BIT_CASES) abort();
    unsigned unary = unary_carries(base, 0);
    unsigned shifted = unary_carries(base, 1);
    if (shifted != 2 * SHIFT_CARRY_CASES) abort();
    if (unary != 2 * UNARY_CASES) abort();
    unsigned feedback = condition_feedback(base);
    if (feedback != 2 * FEEDBACK_CASES) abort();
    unsigned aliases = byte_aliases(base);
    if (aliases != 2 * ALIAS_CASES) abort();
    unsigned byte_ops = byte_carries(base);
    if (byte_ops != 2 * BYTE_CARRY_CASES) abort();
    unsigned limbs = limb_carries(base);
    if (limbs != 2 * LIMB_CASES) abort();
    unsigned top = top_byte_flags(base);
    if (top != 2 * TOP_BYTE_CASES) abort();
    unsigned rotates = rotated_flags(base);
    if (rotates != 2 * ROTATE_CASES) abort();
    extended += updates + partial + updated + shifts + unary + aliases + byte_ops;
    extended += limbs + top + rotates + shifted + feedback;
    printf("feedback_sequences=%u\n", feedback);
    printf("shift_carry_sequences=%u\n", shifted);
    printf("rotate_sequences=%u\n", rotates);
    printf("top_byte_sequences=%u\n", top);
    printf("limb_sequences=%u\n", limbs);
    printf("byte_carry_sequences=%u\n", byte_ops);
    printf("byte_alias_sequences=%u\n", aliases);
    printf("unary_carry_sequences=%u\n", unary);
    printf("shifted_bit_sequences=%u\n", shifts);
    printf("updated_select_sequences=%u\n", updated);
    printf("partial_flag_sequences=%u\n", partial);
    printf("indexed_carries=%u\n", updates);
    printf("indexed_branches=%u extended_sequences=%u total_sequences=%u\n",
           branches, extended + branches, passed + extended + branches);
    printf("indexed_selects=%u\n", selects);
    printf("emitted_sequences=%u native_sha=%d\n", count / 2, sha);
    for (unsigned op = 0; op < OP_COUNT; ++op) {
        if (!coverage[op]) {
            fprintf(stderr, "untested opcode %u\n", op);
            exit(1);
        }
    }
    printf("fixed_carries=%u fixed_shuffles=%u\n", carries, shuffles);
    printf("fixed_scalar=%u prefix_searches=%u nibble_maps=%u partitions=%u "
           "native_avx512=%d native_bmi2=%d\n", scalars, searches, maps, splits, avx512, bmi2);
    printf("instructions_modeled=%u diff_sequences=%u diff_mismatches=%u\n",
           (unsigned)OP_COUNT, passed, mismatches);
}

int main(int argc, char **argv)
{
    if (!__builtin_cpu_supports("avx2")) {
        fprintf(stderr, "AVX2 hardware required\n");
        return 1;
    }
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
