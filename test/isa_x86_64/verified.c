/* Instruction contracts for the native backends, independent of TVal.
   Only the model sees malformed code. In particular, an ISA-valid change
   of register, width or branch target can still violate a Blade contract. */
#include "model/x86.h"
#include "enc/simd.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#ifdef NDEBUG
#error "Encoding tests require assertions"
#endif

enum { BASE = 0x400000, PC = BASE + 256, TRAP = BASE + 141,
       DATA = BASE + PAGE, END = DATA + PAGE };
static X86 x;
static uint8_t mem[3 * PAGE], pages[3], expected[PAGE];
static uint8_t *const data = mem + PAGE;
static uint64_t *const r = x.cpu.gpr;
static unsigned checks, controls;

static void reset(void)
{
    x.cpu.rip = PC;
    x.cpu.rflags = 0x202;
    x.defined = STATUS;
    for (unsigned i = 0; i < 16; ++i) r[i] = UINT64_C(0xa18bc930fedcba40) + i;
    r[RSP] = DATA + 96;
    memset(x.cpu.upper, 0xb7, sizeof x.cpu.upper);
    memset(x.cpu.k, 0xa3, sizeof x.cpu.k);
    memset(x.cpu.ymm, 0x5a, sizeof x.cpu.ymm);
    memset(data, 0xad, PAGE);
    memset(expected, 0xad, PAGE);
}

static int step(enum X86Op want, unsigned size, uint64_t target)
{
    enum X86Op op;
    uint64_t pc = x.cpu.rip;
    return x86_step(&x, &op) == STEP && op == want &&
           x.cpu.rip == (target ? target : pc + size);
}

/* Each proper prefix must fault on instruction fetch, not silently shorten
   an immediate or displacement. The second page has no execute permission. */
static void boundary(const uint8_t *bytes, unsigned n)
{
    uint64_t pc = x.cpu.rip;
    unsigned defined = x.defined;
    uint8_t snapshot[PAGE];
    memcpy(snapshot, data, PAGE);
    for (unsigned k = 0; k < n; ++k) {
        memcpy(mem + PAGE - k, bytes, k);
        x.cpu.rip = DATA - k;
        Cpu before;
        memcpy(&before, &x.cpu, sizeof before);
        enum X86Op op = OP_COUNT;
        assert(x86_step(&x, &op) == PAGE_FAULT && op == OP_COUNT);
        assert(!memcmp(&x.cpu, &before, sizeof before) && x.defined == defined);
        assert(!memcmp(snapshot, data, PAGE));
        ++controls;
    }
    x.cpu.rip = pc;
}

static int same_state(const Cpu *want)
{
    return !memcmp(want->gpr, r, sizeof want->gpr) &&
           !memcmp(want->ymm, x.cpu.ymm, sizeof want->ymm) &&
           !memcmp(want->upper, x.cpu.upper, sizeof want->upper) &&
           !memcmp(want->k, x.cpu.k, sizeof want->k) &&
           want->mxcsr == x.cpu.mxcsr && !memcmp(data, expected, PAGE);
}

static void one(const uint8_t *bytes, unsigned n, enum X86Op op, Cpu want)
{
    boundary(bytes, n);
    x.cpu.rip = PC;
    memcpy(mem + PC - BASE, bytes, n);
    uint64_t flags = x.cpu.rflags;
    assert(step(op, n, 0) && same_state(&want));
    if (op == SETCC || op == CMOVCC || op == LEA || op == MOV || op == MOVZX)
        assert(x.cpu.rflags == flags);
    ++checks;
}

/* The compact ABI saves BX then R12..R15. SP/BP never hold values. */
static int home(unsigned reg, unsigned saved)
{
    static const unsigned mask[] = {0x0fc7,0x0fcf,0x1fcf,0x3fcf,0x7fcf,0xffcf};
    return (mask[saved] >> reg) & 1;
}

/* Infer the store source from 16 distinct register values, not from the
   ModRM. An ordinary store of RSP is valid x86, but never a value store. */
static int value_store(const uint8_t *code, unsigned n, unsigned width, unsigned saved)
{
    reset();
    r[RAX] = DATA + 19;
    Cpu before = x.cpu;
    memcpy(mem + PC - BASE, code, n);
    if (!step(MOV, n, 0) || x.cpu.rflags != before.rflags) return 0;
    if ((code[0] & 0xf0) == 0x40 && (code[0] == 0x40 || (code[0] & 2))) return 0;
    for (unsigned source = 0; source < 16; ++source) {
        memcpy(expected + 19, &before.gpr[source], width);
        if (same_state(&before)) return home(source, saved);
    }
    return 0;
}

static void compact(void)
{
    uint8_t code[16];
    for (unsigned reg = 0; reg < 16; ++reg) {
        for (unsigned width = 1; width <= 8; width *= 2) {
            XCode out = x_init(code, sizeof code, NULL, 0);
            x_alu(&out, X_MOV, 8 * width, reg, xm(X_AX, 0), 1);
            unsigned prefix = width == 8 || reg >= 8 || (width == 1 && reg >= 4);
            assert(!out.error && out.n == 2 + prefix + (width == 2));
            boundary(code, out.n);
            for (unsigned saved = 0; saved <= 5; ++saved) {
                int valid = value_store(code, out.n, width, saved);
                int bare_rex = width == 1 && reg >= 4 && reg <= 7;
                assert(valid == (home(reg, saved) && !bare_rex));
                if (valid) ++checks; else ++controls;
            }
        }
        for (unsigned size = 4; size <= 8; size += 4) {
            for (unsigned form = 0; form < 3; ++form) {
                reset();
                Cpu want = x.cpu;
                XCode out = x_init(code, sizeof code, NULL, 0);
                int k = form ? -1234567 : -7;
                if (form == 2) x_imul(&out, 8 * size, X_AX, xr(reg));
                else x_imuli(&out, 8 * size, X_AX, xr(reg), k);
                unsigned n = (form == 1 ? 6 : 3) + (size == 8 || reg >= 8);
                assert(!out.error && out.n == n);
                uint64_t v = r[reg] * (form == 2 ? r[RAX] : (uint64_t)k);
                want.gpr[RAX] = size == 4 ? (uint32_t)v : v;
                one(code, n, IMUL, want);
            }
        }
    }
    static const uint8_t raw_sp[] = {0x48,0x89,0x20};
    assert(!value_store(raw_sp, 3, 8, 5));
    assert(!memcmp(data + 19, &r[RSP], 8));
    ++controls;
    static const uint8_t sp_mul[][4] = {{0x48,0x6b,0xe0,3}, {0x48,0x0f,0xaf,0xe0}};
    for (unsigned i = 0; i < 2; ++i) {
        reset();
        uint64_t sp = r[RSP];
        memcpy(mem + PC - BASE, sp_mul[i], 4);
        assert(step(IMUL, 4, 0) && r[RSP] != sp);
        ++controls;
    }

    /* Literal stores distinguish 16-bit immediates, sign-extended imm32,
       GPR extension and the mandatory SIB byte for an R12 base. */
    static const struct {
        unsigned base, width, n;
        uint8_t bytes[9];
    } stores[] = {
        {RAX,1,3,{0xc6,0x00,0xfe}}, {RAX,2,5,{0x66,0xc7,0x00,0xfe,0xff}},
        {RAX,4,6,{0xc7,0x00,0xfe,0xff,0xff,0xff}},
        {RAX,8,7,{0x48,0xc7,0x00,0xfe,0xff,0xff,0xff}},
        {R12,4,9,{0x41,0xc7,0x44,0x24,0x0c,0xfe,0xff,0xff,0xff}},
        {R13,4,8,{0x41,0xc7,0x45,0,0xfe,0xff,0xff,0xff}}
    };
    for (unsigned i = 0; i < sizeof stores / sizeof *stores; ++i) {
        reset();
        unsigned base = stores[i].base, width = stores[i].width;
        int offset = base == R12 ? 12 : 0;
        r[base] = DATA + 23 - offset;
        XCode out = x_init(code, sizeof code, NULL, 0);
        x_imm(&out, X_MOV, width * 8, xm(base, offset), -2);
        assert(!out.error && out.n == stores[i].n && !memcmp(code, stores[i].bytes, out.n));
        uint64_t value = UINT64_MAX - 1;
        memcpy(expected + 23, &value, width);
        one(code, out.n, MOV, x.cpu);
    }
}

/* Branch displacements are pinned at PC=256. Compare against the absolute
   destination (141) rather than deriving a target from the bytes under test. */
enum Path { DESCRIPTOR, STACK, WINDOW };
static const uint8_t descriptor[] = {
    0x48,0x3b,0x48,8, 0x0f,0x83,0x83,0xff,0xff,0xff, 0x48,0x8b,0
};
static const uint8_t stack[] = {
    0x48,0x89,0xc1, 0x58,0x5a, 0x48,0x39,0xd1, 0x0f,0x83,0x7f,0xff,0xff,0xff
};
static const uint8_t window[] = {
    0x48,0x8b,0x50,8, 0x48,0x83,0xea,0, 0x0f,0x82,0x7f,0xff,0xff,0xff,
    0x48,0x39,0xd1, 0x0f,0x87,0x76,0xff,0xff,0xff, 0x48,0x8b,0, 0x48,1,0xc8
};

static int guarded(enum Path path, unsigned width, uint64_t n, uint64_t i)
{
    reset();
    uint64_t base = END - 17;
    for (unsigned j = 0; j < 17; ++j) mem[base - BASE + j] = 0xf7 - j;
    r[RAX] = path == STACK ? i : DATA + 48;
    if (path != STACK) r[RCX] = i;
    unsigned slot = (path == STACK ? r[RSP] : r[RAX]) - BASE;
    memcpy(mem + slot, &base, 8);
    memcpy(mem + slot + 8, &n, 8);
    memcpy(expected, data, PAGE);
    Cpu want = x.cpu;
    uint64_t *g = want.gpr;
    if (path == WINDOW) {
        /* No addition of i + width: that could wrap on a hostile index. */
        g[RDX] = n - width;
        if (!step(MOV, 4, 0) || !step(SUB, 4, 0) || !step(JCC, 6, n < width ? TRAP : 0))
            return 0;
        if (n < width) return same_state(&want);
        if (!step(CMP, 3, 0) || !step(JCC, 6, i > n - width ? TRAP : 0)) return 0;
        if (i > n - width) return same_state(&want);
        assert(i + width <= 17);
        g[RAX] = 0;
        memcpy(&g[RAX], mem + base - BASE + i, width);
        return step(MOV, 3, 0) && step(ADD, 3, 0) &&
               step(width == 2 ? MOVZX : MOV, width == 4 ? 2 : 3, 0) && same_state(&want);
    }
    if (path == STACK) {
        g[RCX] = i;
        g[RAX] = base;
        g[RDX] = n;
        g[RSP] += 16;
        if (!step(MOV, 3, 0) || !step(POP, 1, 0) || !step(POP, 1, 0)) return 0;
    }
    if (!step(CMP, path == STACK ? 3 : 4, 0) || !step(JCC, 6, i >= n ? TRAP : 0))
        return 0;
    if (i >= n) return same_state(&want);
    if (path == DESCRIPTOR && !step(MOV, 3, 0)) return 0;
    g[RAX] = base + width * i;
    if (width == 2 || width == 4 || width == 8) {
        if (!step(LEA, 4, 0)) return 0;
    } else {
        g[RCX] *= width;
        if (width > 1 && !step(IMUL, 4, 0)) return 0;
        if (!step(ADD, 3, 0)) return 0;
    }
    return same_state(&want);
}

static void guards(void)
{
    uint8_t *p = mem + PC - BASE;
    for (unsigned path = DESCRIPTOR; path <= WINDOW; ++path) {
        /* Every positive width fitting a signed imm8. */
        for (unsigned w = 1; w < 128; ++w) {
            if (path == WINDOW && w != 2 && w != 4 && w != 8) continue;
            XCode out = x_init(p, 48, NULL, 0);
            if (path == WINDOW) {
                x_bytes(&out, window, sizeof window);
                p[7] = w;
                if (w == 2) x_extend(&out, 0, 32, X_AX, 16, xm(X_AX, 0));
                else x_alu(&out, X_MOV, w * 8, X_AX, xm(X_AX, 0), 0);
                assert(out.n == (w == 4 ? 31 : 32));
                const uint8_t *load = p + sizeof window;
                if (w == 2) assert(!memcmp(load, "\x0f\xb7\x00", 3));
                if (w == 4) assert(!memcmp(load, "\x8b\x00", 2));
                if (w == 8) assert(!memcmp(load, "\x48\x8b\x00", 3));
            } else {
                if (path == STACK) x_bytes(&out, stack, sizeof stack);
                else x_bytes(&out, descriptor, sizeof descriptor);
                unsigned start = out.n;
                if (w == 2 || w == 4 || w == 8) {
                    uint8_t lea[] = {0x48,0x8d,4,w == 2 ? 0x48 : w == 4 ? 0x88 : 0xc8};
                    x_lea(&out, 64, X_AX, xs(X_AX, X_CX, w, 0));
                    assert(out.n == start + 4 && !memcmp(p + start, lea, 4));
                } else {
                    if (w != 1) x_imuli(&out, 64, X_CX, xr(X_CX), w);
                    x_alu(&out, X_ADD, 64, X_CX, xr(X_AX), 1);
                    uint8_t advance[] = {0x48,0x6b,0xc9,w,0x48,0x01,0xc8};
                    unsigned skip = w == 1 ? 4 : 0;
                    assert(out.n == start + sizeof advance - skip &&
                           !memcmp(p + start, advance + skip, sizeof advance - skip));
                }
            }
            assert(!out.error);
            for (unsigned n = 0; n <= 17; ++n) {
                for (unsigned i = 0; i <= 18; ++i) {
                    assert(guarded(path, w, n, i));
                    ++checks;
                }
                assert(guarded(path, w, n, UINT64_MAX));
                ++checks;
            }
            /* Every malformed path gets a witness: exercise both comparison
               outcomes, including the last legal element and unsigned wrap. */
            unsigned branch = path == DESCRIPTOR ? 4 : 8;
            boundary(p + branch, 6);
            p[branch + 2] ^= 1;
            assert(!guarded(path, w, 0, UINT64_MAX));
            p[branch + 2] ^= 1;
            p[branch + 1] ^= 1;
            assert(!guarded(path, w, 0, UINT64_MAX));
            p[branch + 1] ^= 1;
            controls += 2;
            if (path == WINDOW) {
                p[19] ^= 1;
                assert(!guarded(path, w, w, 1));
                p[19] ^= 1;
                p[18] = 0x83; /* JAE instead of JA */
                assert(!guarded(path, w, w, 0));
                p[18] = 0x87;
                p[7] ^= 1;
                assert(!guarded(path, w, w, 0));
                p[7] ^= 1;
                p[out.n - 1] = 0x20; /* load into SP */
                assert(!guarded(path, w, 17, 1));
                controls += 4;
            } else {
                p[branch + 1] = 0x8d; /* JGE rather than unsigned JAE */
                assert(!guarded(path, w, 1, UINT64_MAX));
                p[branch + 1] = 0x83;
                ++controls;
                unsigned scale = path == STACK ? sizeof stack : sizeof descriptor;
                p[scale + (w == 1 ? 2 : 3)] ^= w == 1 ? 1 : 0x40;
                assert(!guarded(path, w, 17, 2));
                ++controls;
            }
        }
    }
}

static void conditions(void)
{
    for (unsigned flags = 0; flags < 4; ++flags) {
        reset();
        unsigned below = flags & 1, equal = flags >> 1;
        x.cpu.rflags |= below * CF | equal * ZF;
        Cpu want = x.cpu;
        static const uint8_t sets[] = {0x92,0x94,0x95};
        for (unsigned i = 0; i < sizeof sets; ++i) {
            uint8_t code[] = {0x0f,sets[i],0xc2};
            unsigned value = i == 0 ? below : i == 1 ? equal : !equal;
            want.gpr[RDX] = (r[RDX] & ~UINT64_C(255)) | value;
            one(code, 3, SETCC, want);
        }
        one((const uint8_t[]){0x48,0x0f,0xa3,0xc1}, 4, BT, want);
        assert((x.cpu.rflags & CF) == ((r[RCX] >> (r[RAX] % 64)) & 1));
        x.cpu.rflags = want.rflags;
        if (!below) want.gpr[RAX] = r[RCX];
        one((const uint8_t[]){0x48,0x0f,0x43,0xc1}, 4, CMOVCC, want);
        r[RAX] = UINT64_MAX;
        want.gpr[RAX] = equal ? r[RCX] : UINT64_MAX;
        one((const uint8_t[]){0x48,0x0f,0x44,0xc1}, 4, CMOVCC, want);
        want.gpr[RAX] = (r[RAX] & ~UINT64_C(255)) | (r[RAX] & r[RDX] & 255);
        one((const uint8_t[]){0x20,0xd0}, 2, AND, want);
        x.cpu.rflags = want.rflags;
        want.gpr[RAX] = (r[RAX] & ~UINT64_C(255)) | !equal;
        one((const uint8_t[]){0x0f,0x95,0xc0}, 3, SETCC, want);
        want.gpr[RDX] |= !equal;
        one((const uint8_t[]){0x08,0xc2}, 2, OR, want);
        want.gpr[RAX] = r[RAX] & 1;
        one((const uint8_t[]){0x83,0xe0,1}, 3, AND, want);
    }
    for (unsigned shift = 1; shift <= 3; shift += 2) {
        reset();
        Cpu want = x.cpu;
        want.gpr[RCX] = (r[RCX] >> shift) | (UINT64_MAX << (64 - shift));
        uint8_t code[] = {0x48,shift == 1 ? 0xd1 : 0xc1,0xf9,3};
        one(code, shift == 1 ? 3 : 4, SAR, want);
    }
    reset();
    r[RAX] = DATA + 23;
    Cpu want = x.cpu;
    uint64_t v = 0;
    memcpy(&v, data + 23, 8);
    ++v;
    memcpy(expected + 23, &v, 8);
    one((const uint8_t[]){0x48,0x83,0x00,1}, 4, ADD, want);
    --v;
    memcpy(expected + 23, &v, 8);
    one((const uint8_t[]){0x48,0x83,0x28,1}, 4, SUB, want);
    want.gpr[RCX] = r[R9] - 1;
    one((const uint8_t[]){0x49,0x8d,0x49,0xff}, 4, LEA, want);
    want.gpr[RAX] = r[RAX] + 4 * r[RAX];
    one((const uint8_t[]){0x48,0x8d,0x04,0x80}, 4, LEA, want);
    want.gpr[RAX] = r[RAX] + 8 * r[RAX];
    one((const uint8_t[]){0x48,0x8d,0x04,0xc0}, 4, LEA, want);
}

static void prefixes(void)
{
    static const uint8_t loads[][4] = {
        {0x0f,0xb6,0x3c,8}, {0x0f,0xb7,0x3c,8}, {0x8b,0x3c,8}, {0x0f,0xb7,4,0x48}
    };
    for (unsigned k = 0; k < 4; ++k) {
        reset();
        unsigned width = k == 3 ? 2 : 1u << k, n = width == 4 ? 3 : 4;
        r[RCX] = 7;
        r[RAX] = END - width - 7 * (k == 3 ? 2 : 1);
        Cpu want = x.cpu;
        uint64_t value = 0;
        for (unsigned j = 0; j < width; ++j) {
            data[PAGE - width + j] = expected[PAGE - width + j] = 0xb1 + j;
            value |= (uint64_t)(0xb1 + j) << (8 * j);
        }
        want.gpr[k == 3 ? RAX : RDI] = value;
        one(loads[k], n, width == 4 ? MOV : MOVZX, want);
        if (k == 3) continue;
        uint8_t *p = mem + PC - BASE;
        p[n - 2] = 0x24; /* SP rather than DI */
        x.cpu.rip = PC;
        assert(step(width == 4 ? MOV : MOVZX, n, 0) && !same_state(&want));
        ++controls;
    }
    /* A short prefix can be loaded together iff the u32 cursor will not
       wrap in the middle. The branch is unsigned and includes equality. */
    for (unsigned length = 2; length <= 4; ++length) {
        unsigned skip = 9 + (length - 1) * 11;
        for (uint64_t i = UINT32_MAX - 4; i <= UINT32_MAX; ++i) {
            reset();
            r[RCX] = i;
            uint8_t code[] = {0x83,0xf9,0x100-length, 0x0f,0x86,skip,0,0,0};
            memcpy(mem + PC - BASE, code, sizeof code);
            uint64_t next = i + length <= (UINT64_C(1) << 32) ? PC + 9 + skip : 0;
            Cpu want = x.cpu;
            assert(step(CMP, 3, 0) && step(JCC, 6, next) && same_state(&want));
            ++checks;
            if (next) {
                x.cpu.rip = PC + 3;
                mem[PC - BASE + 5] += 1;
                assert(!step(JCC, 6, next));
                ++controls;
            } else {
                want.gpr[RCX] = (uint32_t)(i + 1);
                one((const uint8_t[]){0xff,0xc1}, 2, INC, want);
            }
        }
    }
    /* Three-byte fast path has a trailing byte, not a dword over-read. */
    reset();
    r[RAX] = END - 10;
    r[RCX] = 7;
    Cpu want = x.cpu;
    want.gpr[RDI] = 0xadad;
    want.gpr[RCX] = 9;
    want.gpr[RSI] = 0xad0000;
    want.gpr[RDI] |= want.gpr[RSI];
    static const uint8_t triple[] = {0x0f,0xb7,0x3c,8, 0x83,0xc1,2, 0x0f,0xb6,0x34,8,
                                     0xc1,0xe6,16, 9,0xf7, 0x81,0xff,0xad,0xad,0xad,0};
    memcpy(mem + PC - BASE, triple, sizeof triple);
    assert(step(MOVZX, 4, 0) && step(ADD, 3, 0) && step(MOVZX, 4, 0) &&
           step(SHL, 3, 0) && step(OR, 2, 0) && step(CMP, 6, 0) &&
           (x.cpu.rflags & ZF) && same_state(&want));
    ++checks;
}

static void small_blocks(void)
{
    /* Both loads precede either store. Check overlap in both directions,
       the 16-byte special case and every displaced tail through 32. */
    for (unsigned tail = 0; tail <= 16; ++tail) {
        for (unsigned dest = 13; dest <= 54; ++dest) {
            reset();
            for (unsigned i = 0; i < 96; ++i) data[i] = i;
            memcpy(expected, data, PAGE);
            memmove(expected + dest, expected + 33, 16 + tail);
            r[RAX] = DATA + 33;
            r[RDI] = DATA + dest;
            Cpu want = x.cpu;
            memcpy(want.ymm[0].b, data + 33, 16);
            if (tail) memcpy(want.ymm[1].b, data + 33 + tail, 16);
            uint8_t copy[] = {0xf3,0x0f,0x6f,0x48,tail, 0xf3,0x0f,0x6f,0,
                              0xf3,0x0f,0x7f,7, 0xf3,0x0f,0x7f,0x4f,tail};
            memcpy(mem + PC - BASE, copy + (tail ? 0 : 5), tail ? sizeof copy : 8);
            if (tail) assert(step(MOVDQU, 5, 0));
            assert(step(MOVDQU, 4, 0) && step(MOVDQU, 4, 0));
            if (tail) assert(step(MOVDQU, 5, 0));
            assert(same_state(&want));
            ++checks;

            x.cpu.rip = PC;
            r[RAX] = want.gpr[RAX] = DATA + dest;
            memset(expected + dest, 0, 16 + tail);
            memset(want.ymm[0].b, 0, 16);
            uint8_t zero[] = {0x66,0x0f,0xef,0xc0, 0xf3,0x0f,0x7f,0, 0xf3,0x0f,0x7f,0x40,tail};
            memcpy(mem + PC - BASE, zero, sizeof zero);
            assert(step(PXOR, 4, 0) && step(MOVDQU, 4, 0) && step(MOVDQU, 5, 0));
            assert(same_state(&want) && x.cpu.rflags == want.rflags);
            ++checks;
        }
    }
}

/* Clean caller operands before testing the escape tag, leaving RAX and
   RDX intact. A local escape also discards two pending operands. */
static void effects(void)
{
    uint8_t *p = mem + PC - BASE;
    for (unsigned args = 1; args <= 16; ++args) {
        for (unsigned tag = 0; tag <= 1; ++tag) {
            reset();
            for (unsigned i = 0; i < 18; ++i) data[96 + 8 * i] = i + 1;
            memcpy(expected, data, PAGE);
            r[RDX] = tag;
            Cpu want = x.cpu;
            XCode out = x_init(p, 32, NULL, 0);
            if (args < 4) {
                for (unsigned i = 0; i < args; ++i) x_put(&out, 0x59, 1);
            } else {
                x_imm(&out, X_ADD, 64, xr(X_SP), 8 * args);
            }
            unsigned offset = out.n;
            static const uint8_t test[] = {0x48,0x83,0xfa,0, 0x0f,0x84,2,0,0,0, 0x59,0x59};
            x_bytes(&out, test, sizeof test);
            assert(!out.error);
            if (args < 4) {
                for (unsigned i = 0; i < args; ++i) assert(step(POP, 1, 0));
            } else assert(step(ADD, args < 16 ? 4 : 7, 0));
            want.gpr[RSP] += 8 * args;
            if (args < 4) memcpy(&want.gpr[RCX], data + 88 + 8 * args, 8);
            assert(same_state(&want) && step(CMP, 4, 0) && step(JCC, 6, tag ? 0 : PC + out.n));
            if (tag) {
                want.gpr[RSP] += 16;
                memcpy(&want.gpr[RCX], data + 104 + 8 * args, 8);
                assert(step(POP, 1, 0) && step(POP, 1, 0));
            }
            assert(same_state(&want) && x.cpu.rip == PC + out.n);
            ++checks;
            if (args == 5) {
                assert(offset == 4 && !memcmp(p, (uint8_t[]){0x48,0x83,0xc4,40}, 4));
                for (unsigned bad = 32; bad <= 48; bad += 16) {
                    p[3] = bad;
                    r[RSP] = DATA + 96;
                    x.cpu.rip = PC;
                    assert(step(ADD, 4, 0) && r[RSP] != DATA + 96 + 40);
                    ++controls;
                }
            }
        }
    }
    /* Return tag before saved-register restoration and frame teardown. */
    static const uint8_t ret[] = {0xba,1,0,0,0, 0x41,0x5c,0x5b,0xc9,0xc3};
    reset();
    r[RBP] = DATA + 128;
    uint64_t slots[] = {123,345,0,0,DATA + 160,PC + 99};
    memcpy(data + 96, slots, sizeof slots);
    memcpy(expected, data, PAGE);
    Cpu want = x.cpu;
    want.gpr[RDX] = 1;
    want.gpr[R12] = 123;
    want.gpr[RBX] = 345;
    want.gpr[RSP] = DATA + 144;
    want.gpr[RBP] = DATA + 160;
    memcpy(p, ret, sizeof ret);
    assert(step(MOV, 5, 0) && step(POP, 2, 0) && step(POP, 1, 0) &&
           step(LEAVE, 1, 0) && step(RET, 1, PC + 99) && same_state(&want));
    ++checks;
}

static void stores(void)
{
    /* Stage zero saves an inferred scalar without moving the stack. */
    for (int disp = -8; disp >= -136; disp -= 128) {
        reset();
        r[RBP] = DATA + 152;
        memcpy(expected + 152 + disp, &r[RAX], 8);
        uint8_t code[] = {0x48,0x89,disp == -8 ? 0x45 : 0x85,disp,255,255,255};
        unsigned n = disp == -8 ? 4 : 7;
        one(code, n, MOV, x.cpu);
        for (unsigned reg = 0; reg < 16; ++reg) {
            uint8_t cmp[] = {reg < 8 ? 0x48 : 0x4c,0x3b,(code[2] | (reg % 8) << 3),
                             disp,255,255,255};
            one(cmp, n, CMP, x.cpu);
            assert(!!(x.cpu.rflags & ZF) == (reg == RAX));
        }
    }
    /* Compact R12 slots require a no-index SIB even for a small offset.
       Some noncanonical SIBs are valid aliases: x86 ignores scale when
       there is no index. Check canonical bytes as well as execution. */
    uint8_t encoded[8], code[] = {0x49,0x89,0x44,0x24,16};
    XCode out = x_init(encoded, sizeof encoded, NULL, 0);
    x_alu(&out, X_MOV, 64, X_AX, xm(X_R12, 16), 1);
    assert(!out.error && out.n == sizeof code && !memcmp(encoded, code, sizeof code));
    for (unsigned bit = 0; bit <= 24; ++bit) {
        reset();
        r[R12] = DATA + 16;
        memcpy(expected + 32, &r[RAX], 8);
        Cpu want = x.cpu;
        if (bit == 24) {
            one(code, sizeof code, MOV, want);
            break;
        }
        unsigned field = bit < 8 ? 0 : bit < 16 ? 2 : 3;
        code[field] ^= 1u << (bit % 8);
        memcpy(mem + PC - BASE, code, sizeof code);
        int same = step(MOV, sizeof code, 0) && same_state(&want);
        assert(same == (bit >= 22) && memcmp(encoded, code, sizeof code));
        code[field] ^= 1u << (bit % 8);
        ++controls;
    }
}

static void strings(void)
{
    static const uint8_t qword[] = {0xf3,0x48,0xa7};
    reset();
    r[RCX] = 0; /* invalid pointers must not be touched */
    one(qword, 3, CMPS, x.cpu);
    assert(x.cpu.rflags == 0x202);
    reset();
    r[RCX] = 2;
    r[RSI] = END - 8;
    r[RDI] = DATA + 8;
    Cpu want = x.cpu;
    want.gpr[RCX] = 1;
    want.gpr[RSI] = END;
    want.gpr[RDI] = DATA + 16;
    memcpy(mem + PC - BASE, qword, sizeof qword);
    assert(x86_step(&x, NULL) == PAGE_FAULT && x.cpu.rip == PC);
    assert(x.cpu.rflags == want.rflags && same_state(&want));
    ++controls;
    reset();
    r[RCX] = 2;
    r[RSI] = END - 8;
    r[RDI] = DATA + 8;
    x.cpu.rflags |= 1 << 10;
    want = x.cpu;
    want.gpr[RCX] = 0;
    want.gpr[RSI] -= 16;
    want.gpr[RDI] -= 16;
    one(qword, 3, CMPS, want);
    assert(x.cpu.rflags & ZF);
}

/* Pin actual instruction boundaries from codegen/compact_indices.blade.
   Dev computes the address separately. Both release profiles fold it
   into MOVZX. Neither may shorten or sign-extend the 128-element guard. */
static void compact_guards(void)
{
    static const struct { unsigned pc, limit, separate; uint8_t code[17]; } forms[] = {
        {0x179,127,1,{0x48,0x83,0xf9,0x7f, 0x0f,0x83,0x0a,0xff,0xff,0xff,
                      0x48,0x8d,4,0x48, 0x0f,0xb7,0}},
        {0x1af,127,0,{0x48,0x83,0xf9,0x7f, 0x0f,0x83,0xd4,0xfe,0xff,0xff,
                      0x0f,0xb7,4,0x48}},
        {0x1f7,128,0,{0x48,0x81,0xf9,0x80,0,0,0, 0x0f,0x83,0x89,0xfe,0xff,0xff,
                      0x0f,0xb7,4,0x48}}
    };
    static const uint64_t edge[] = {0,1,126,127,128,UINT32_MAX,UINT64_C(1) << 32,UINT64_MAX};
    for (unsigned i = 0; i < sizeof forms / sizeof *forms; ++i) {
        unsigned pc = forms[i].pc, n = forms[i].limit;
        uint8_t *p = mem + pc;
        memcpy(p, forms[i].code, sizeof forms[i].code);
        for (unsigned j = 0; j < sizeof edge / sizeof *edge; ++j) {
            reset();
            x.cpu.rip = BASE + pc;
            r[RAX] = END - 2 * n;
            r[RCX] = edge[j];
            for (unsigned k = 0; k < n; ++k) {
                data[PAGE - 2 * (n - k)] = expected[PAGE - 2 * (n - k)] = k;
            }
            Cpu want = x.cpu;
            assert(step(CMP, n == 127 ? 4 : 7, 0));
            assert(step(JCC, 6, edge[j] >= n ? TRAP : 0));
            if (edge[j] < n) {
                if (forms[i].separate) assert(step(LEA, 4, 0));
                assert(step(MOVZX, forms[i].separate ? 3 : 4, 0));
                want.gpr[RAX] = 0xad00 + edge[j];
            }
            assert(same_state(&want));
            ++checks;
        }
        /* Equality is the first invalid element. JA would fall through. */
        unsigned branch = n == 127 ? 4 : 7;
        p[branch + 1] = 0x87;
        x.cpu.rip = BASE + pc;
        r[RCX] = n;
        assert(step(CMP, branch, 0) && step(JCC, 6, 0) && x.cpu.rip != TRAP);
        ++controls;
    }
}

/* Test the entire REX.R/X/B cross product at the register-bank boundary.
   LEA never dereferences its operand, so include the full disp32 extremes. */
static void addressing(void)
{
    static const int bases[] = {X_NONE,X_SP,X_BP,X_DI,X_R8,X_R12,X_R13};
    static const int indices[] = {X_NONE,X_DI,X_R8,X_R12};
    static const int32_t offsets[] = {INT32_MIN,-129,-128,0,127,128,INT32_MAX};
    uint8_t code[16];
    for (unsigned dst = 0; dst < 16; ++dst)
    for (unsigned b = 0; b < sizeof bases / sizeof *bases; ++b)
    for (unsigned i = 0; i < sizeof indices / sizeof *indices; ++i)
    for (unsigned d = 0; d < sizeof offsets / sizeof *offsets; ++d) {
        int base = bases[b], index = indices[i], disp = offsets[d];
        int scale = i ? 1 << (d % 4) : 1;
        reset();
        Cpu want = x.cpu;
        want.gpr[dst] = (uint64_t)disp + (b ? r[base] : 0) + (i ? r[index] * scale : 0);
        XCode out = x_init(code, sizeof code, NULL, 0);
        x_lea(&out, 64, dst, xs(base, index, scale, disp));
        unsigned sib = !b || i || base == X_SP || base == X_R12;
        unsigned bytes = !b || disp < -128 || disp > 127 ? 4 :
                         disp || base == X_BP || base == X_R13;
        assert(!out.error && out.n == 3 + sib + bytes);
        assert(code[0] == 0x48 + (dst >= 8) * 4 + (index >= 8) * 2 + (base >= 8));
        one(code, out.n, LEA, want);
    }
}

/* The compact frame operand replaces load then push. Conditional fresh
   slice forwarding tests a byte slot directly and selects a full pointer. */
static void frame_edges(void)
{
    static const int32_t edge[] = {INT32_MIN,-129,-128,-1,0,127,128,INT32_MAX};
    uint8_t code[16];
    for (unsigned i = 0; i < sizeof edge / sizeof *edge; ++i) {
        reset();
        int disp = edge[i], small = disp >= -128 && disp < 128;
        XCode out = x_init(code, sizeof code, NULL, 0);
        x_pushi(&out, disp);
        assert(!out.error && out.n == (small ? 2u : 5u));
        Cpu want = x.cpu;
        want.gpr[RSP] -= 8;
        uint64_t value = disp;
        memcpy(expected + 88, &value, 8);
        one(code, out.n, PUSH, want);

        r[RBP] = (uint64_t)DATA + 512 - disp;
        value = UINT64_C(0x80000000cafebeef);
        memcpy(data + 512, &value, 8);
        memcpy(expected + 512, &value, 8);
        want = x.cpu;
        want.gpr[RSP] -= 8;
        memcpy(expected + 80, &value, 8);
        out = x_init(code, sizeof code, NULL, 0);
        x_stack(&out, 0, 64, xm(X_BP, disp));
        assert(!out.error && out.n == (small ? 3u : 6u) && code[1] == (small ? 0x75 : 0xb5));
        one(code, out.n, PUSH, want);
        for (unsigned nonzero = 0; nonzero < 2; ++nonzero) {
            r[RAX] = DATA + 1024;
            r[RCX] = DATA + 2048;
            data[512] = expected[512] = nonzero;
            out = x_init(code, sizeof code, NULL, 0);
            x_imm(&out, X_CMP, 8, xm(X_BP, disp), 0);
            assert(!out.error && out.n == (small ? 4u : 7u));
            one(code, out.n, CMP, x.cpu);
            assert(!!(x.cpu.rflags & ZF) == !nonzero);
            want = x.cpu;
            if (nonzero) want.gpr[RAX] = r[RCX];
            one((const uint8_t[]){0x48,0x0f,0x45,0xc1}, 4, CMOVCC, want);
        }
    }
}

/* Compare both layouts at all four site alignments. A forward target
   slides with the shortened branch, a backward one does not. The shared
   trap at offset 141 must keep its long form even within rel8 range. */
static void relaxed_targets(void)
{
    static const int delta[] = {-129,-128,-127,-8,0,1,126,127,128};
    uint8_t *p = mem + PC - BASE;
    for (unsigned align = 0; align < 4; ++align)
    for (unsigned cond = 0; cond < 2; ++cond)
    for (unsigned i = 0; i <= sizeof delta / sizeof *delta; ++i) {
        unsigned site = PC + align, width = cond ? 6 : 5;
        int trap = i == sizeof delta / sizeof *delta;
        int d = trap ? (int)TRAP - (int)(site + width) : delta[i];
        unsigned original = site + width + d;
        int fits = !trap && d >= -128 && d <= 127;
        for (int shorten = 0; shorten <= fits; ++shorten) {
            unsigned bytes = shorten ? 2 : width;
            unsigned target = original - (d >= 0 ? width - bytes : 0);
            XLabel end = {target - BASE, 1};
            XCode out = x_init(mem, PAGE, NULL, 0);
            out.n = site - BASE;
            x_branch(&out, cond ? X_E : X_JMP, &end, shorten);
            assert(x_link(&out) && out.n == site - BASE + bytes);
            assert(p[align] == (shorten ? (cond ? 0x74 : 0xeb) : (cond ? 0x0f : 0xe9)));
            reset();
            boundary(p + align, bytes);
            enum X86Op op = cond ? JCC : JMP;
            if (cond) {
                x.cpu.rip = site;
                assert(step(JCC, bytes, 0));
                x.cpu.rflags |= ZF;
                ++checks;
            }
            x.cpu.rip = site;
            assert(step(op, bytes, target));
            ++checks;
            /* A branch one byte off the intended instruction is legal
               hardware behavior but not a valid compiler relocation. */
            unsigned field = align + bytes - (shorten ? 1 : 4);
            int drift = p[field] & 1 ? -1 : 1;
            p[field] ^= 1;
            x.cpu.rip = site;
            assert(step(op, bytes, target + drift) && x.cpu.rip != target);
            ++controls;
        }
    }
}

/* Mod=01 displacement units are 64 for VMOVDQU64, 8 for broadcasts
   and compress stores. A nonmultiple, even +1, needs disp32. */
static void tuples(void)
{
    static const int units[] = {-129,-128,-1,0,1,127,128};
    static const enum XPartition enc[] = {X_LOADQ, X_BROADCASTQ, X_COMPRESSQ};
    static const enum X86Op ops[] = {VMOVDQU64, VPBROADCASTQ, VPCOMPRESSQ};
    for (unsigned op = 0; op < 3; ++op)
    for (unsigned i = 0; i < sizeof units / sizeof *units; ++i)
    for (int extra = 0; extra <= 1; ++extra) {
        int disp = units[i] * (op ? 8 : 64) + extra;
        reset();
        r[R12] = 3;
        r[R13] = (uint64_t)DATA + 17 - disp - 12;
        x.cpu.k[1] = 0x81;
        for (unsigned j = 0; j < 64; ++j) data[17 + j] = expected[17 + j] = j;
        Cpu want = x.cpu;
        if (op == 2) {
            memcpy(expected + 17, want.ymm[15].b, 8);
            memcpy(expected + 25, want.upper[15].b + 24, 8);
        } else {
            for (unsigned j = 0; j < 32; ++j) {
                want.ymm[15].b[j] = op ? j % 8 : j;
                want.upper[15].b[j] = op ? j % 8 : j + 32;
            }
        }
        uint8_t code[16];
        XCode out = x_init(code, sizeof code, NULL, 0);
        x_zmem(&out, enc[op], 15, op == 2, xs(X_R13, X_R12, 4, disp));
        int small = !extra && units[i] >= -128 && units[i] < 128;
        assert(!out.error && out.n == (small ? 8u : 11u));
        assert(code[1] == (op ? 0x12 : 0x11) && code[5] == (small ? 0x7c : 0xbc));
        assert(code[6] == 0xa5 && (!small || code[7] == (uint8_t)units[i]));
        one(code, out.n, ops[op], want);
    }
}

/* Exact backend forms, including immediate bytes after the ModR/M.
   Fetching the final byte must not require the next page to be executable. */
static void fetch_edges(void)
{
    static const struct { enum X86Op op; unsigned n; uint8_t bytes[10]; } forms[] = {
        {MOVD,4,{0x66,0x0f,0x6e,0xc1}}, {PSRLD,5,{0x66,0x0f,0x72,0xd1,1}},
        {MOVMSKPS,3,{0x0f,0x50,0xd2}}, {BSF,3,{0x0f,0xbc,0xc0}},
        {POPCNT,4,{0xf3,0x0f,0xb8,0xc0}}, {VPSRLW,5,{0xc5,0xcd,0x71,0xd5,4}},
        {VPSHUFB,5,{0xc4,0x62,0x6d,0,0xc6}}, {KMOVW,4,{0xc5,0xf8,0x92,0xd8}},
        {VBROADCASTI128,9,{0xc4,0xe2,0x7d,0x5a,5,0,0,0,0}},
        {VPBROADCASTQ,7,{0x62,0xf2,0xfd,0x48,0x59,0x45,2}},
        {VMOVDQU64,7,{0x62,0xf1,0xfe,0x48,0x6f,0x56,0xff}},
        {VPCMPUQ,7,{0x62,0xf3,0xe5,0x4b,0x1e,0xc8,1}},
        {VPCOMPRESSQ,6,{0x62,0xf2,0xfd,0x49,0x8b,0x0f}},
        {SHLX,5,{0xc4,0x42,0xa9,0xf7,0xfd}}, {MOVSB,2,{0xf3,0xa4}},
        {MOVSQ,3,{0xf3,0x48,0xa5}}, {STOSQ,3,{0xf3,0x48,0xab}}, {LODSB,1,{0xac}},
        {SCASB,2,{0xf2,0xae}}, {BTS,5,{0x48,0x0f,0xba,0x2f,63}}, {STC,1,{0xf9}},
        {CPUID,2,{0x0f,0xa2}}, {XGETBV,3,{0x0f,0x01,0xd0}}, {XCHG,2,{0x49,0x90}},
        {MOVDQA,4,{0x66,0x0f,0x6f,7}}, {PSHUFB,5,{0x66,0x0f,0x38,0,7}},
        {PBLENDW,6,{0x66,0x0f,0x3a,14,7,0xaa}}, {PALIGNR,6,{0x66,0x0f,0x3a,15,7,4}},
        {SHA256MSG1,4,{0x0f,0x38,0xcc,7}}, {SHA256MSG2,4,{0x0f,0x38,0xcd,7}},
        {SHA256RNDS2,4,{0x0f,0x38,0xcb,7}}, {CVTSI2SS,5,{0xf3,0x48,0x0f,0x2a,7}},
        {ADDSS,4,{0xf3,0x0f,0x58,7}}, {DIVSS,4,{0xf3,0x0f,0x5e,7}}
    };
    for (unsigned i = 0; i < sizeof forms / sizeof *forms; ++i) {
        reset();
        r[RDI] = r[RBP] = DATA;
        r[RSI] = DATA + 64;
        r[RCX] = 1;
        if (forms[i].op == CPUID) r[RAX] = 1;
        if (forms[i].op == XGETBV) {
            r[RCX] = 0;
            x.cpuid[1][2] = 1u << 27;
        }
        x.cpu.mxcsr = 0x1f80;
        unsigned n = forms[i].n;
        boundary(forms[i].bytes, n);
        memcpy(mem + PAGE - n, forms[i].bytes, n);
        x.cpu.rip = DATA - n;
        assert(step(forms[i].op, n, DATA));
        ++checks;
    }
}

static void unsupported(void)
{
    /* Either invalid or outside the modeled ISA subset. Never execute
       these sequences natively or assume the hardware would fault. */
    static const uint8_t bad[][8] = {
        {0x48,0xc7,8,1}, {0x4c,0x8d,0xc0}, {0x48,0x0f,0xa3,1},
        {0xf2,0x48,0xa7}, {0xf3,0xa7}, {0x48,0xf3,0xa7}, {0xf3,0x48,0xa6},
        {0x66,0xc5,0xf8,0x77}, {0x48,0xc4,0xe2,0x75,0,0xfd},
        {0xc5,0xfc,0x77}, {0xc5,0xf0,0x77}, {0xc4,0xe0,0x7d,0x5a,7},
        {0xc4,0xe2,0x79,0x5a,7}, {0xc4,0xe2,0x7d,0x5a,0xc0},
        {0xc4,0xe2,0x75,0x5a,7}, {0xc4,0xe2,0xfd,0x5a,7},
        {0xc4,0x42,0xad,0xf7,0xfd}, {0x0f,0x50,7}, {0xc5,0xf9,0x71,0x11,4},
        {0xc5,0xfc,0x44,0xd1}, {0xc5,0xf8,0x47,0xd1}, {0xc5,0x78,0x92,0xd8},
        {0x66,0x62,0xf1,0xfe,0x48,0x6f,0x0f}, {0x62,0xf9,0xfe,0x48,0x6f,0x0f},
        {0x62,0xf1,0xfa,0x48,0x6f,0x0f}, {0x62,0xf1,0xfe,0x40,0x6f,0x0f},
        {0x62,0xf1,0xfe,0x68,0x6f,0x0f}, {0x62,0xf2,0xfd,0xc9,0x8b,0x0f},
        {0x62,0xf3,0xe5,0x4b,0x1e,0xc8,2}, {0x62,0xf2,0xfd,0x49,0x8b,0xcf},
        {0xf2,0x0f,0x6f,0}, {0x66,0x0f,0x7f,7}, {0xf3,0x0f,0xef,0xc0}
    };
    for (unsigned i = 0; i < sizeof bad / sizeof *bad; ++i) {
        reset();
        Cpu want = x.cpu;
        memcpy(mem + PC - BASE, bad[i], sizeof bad[i]);
        assert(x86_step(&x, NULL) == INVALID && x.cpu.rip == PC);
        assert(same_state(&want) && x.cpu.rflags == want.rflags);
        ++controls;
    }
}

/* Cross all SIB bytes with each ModRM displacement width and independent
   REX.B/X extensions. Index 4 disappears only when X is clear. Base 5
   disappears only for mod=00, even when B is set. */
static void sib_matrix(void)
{
    for (unsigned ext = 0; ext < 4; ++ext)
    for (unsigned mod = 0; mod < 3; ++mod)
    for (unsigned sib = 0; sib < 256; ++sib) {
        uint8_t raw[8] = {0x48 | ext,0x8d,4 | (mod << 6),sib,0x81,0xff,0xff,0x80};
        unsigned base = (sib & 7) + 8 * (ext & 1);
        unsigned index = ((sib / 8) & 7) + 4 * (ext & 2);
        int absolute = !mod && (sib & 7) == 5;
        unsigned displacement = absolute || mod == 2 ? 4 : mod;
        reset();
        Cpu want = x.cpu;
        uint64_t address = absolute ? 0 : r[base];
        if (index != RSP) address += r[index] * (1u << (sib / 64));
        if (displacement == 1) address -= 127;
        if (displacement == 4) address -= 0x7f00007f;
        want.gpr[RAX] = address;
        one(raw, 4 + displacement, LEA, want);
        Instruction ins;
        assert(x86_decode(raw, 4 + displacement, &ins) == STEP);
        assert(ins.modrm == (unsigned)raw[2] + 1 && ins.sib == sib + 1 && ins.bits == 64);
        assert(ins.rex == raw[0] && ins.length == 4 + displacement && !ins.relative);
        int64_t disp = displacement == 4 ? -0x7f00007f : displacement ? -127 : 0;
        assert(ins.displacement == (uint64_t)disp);
    }
}

/* Keep fixed SHA-NI results on hosts that cannot execute these forms.
   Each record is a single instruction with XMM1=0..3, XMM2=4..7 and
   the implicit XMM0=8..11. All upper lanes must be preserved. */
static void legacy_vectors(void)
{
    static const struct {
        uint8_t opcode;
        enum X86Op op;
        uint32_t lanes[4];
    } cases[] = {
        {0xcc,SHA256MSG1,{0x02004000,0x04008001,0x0600c002,0x08010003}},
        {0xcd,SHA256MSG2,{0x0003c000,0x00036001,0x980000f3,0xdc00a0dc}},
        {0xcb,SHA256RNDS2,{0x14a0028e,0x39915311,0xd4d81e94,0xdb7c454a}}
    };
    for (unsigned k = 0; k < sizeof cases / sizeof *cases; ++k) {
        reset();
        for (unsigned i = 0; i < 4; ++i) {
            x.cpu.ymm[1].d[i] = i;
            x.cpu.ymm[2].d[i] = i + 4;
            x.cpu.ymm[0].d[i] = i + 8;
        }
        uint8_t raw[] = {0x0f, 0x38, cases[k].opcode, 0xca};
        Cpu want = x.cpu;
        memcpy(want.ymm[1].d, cases[k].lanes, sizeof cases[k].lanes);
        one(raw, sizeof raw, cases[k].op, want);
    }
}

static void invalid_form(const uint8_t *bytes, unsigned n)
{
    reset();
    Cpu want = x.cpu;
    Instruction ins;
    assert(x86_decode(bytes, n, &ins) == INVALID);
    memcpy(mem + PC - BASE, bytes, n);
    enum X86Op op = OP_COUNT;
    assert(x86_step(&x, &op) == INVALID && op == OP_COUNT && same_state(&want));
    assert(x.cpu.rip == PC && x.cpu.rflags == want.rflags && x.defined == STATUS);
    ++controls;
}

/* Test reserved and out-of-subset forms only in the closed model. A
   rejection here does not imply an architectural invalid-opcode fault. */
static void reserved_forms(void)
{
    static const uint8_t system[][4] = {
        {0xf4}, {0xfa}, {0xfb}, {0xec}, {0xef}, {0xcf}, {0x0f,0x07},
        {0x0f,0x20,0xc0}, {0x0f,0x22,0xd8}, {0x0f,0x30}, {0x0f,0x32},
        {0x0f,0x34}, {0x0f,0x35}, {0x0f,0x01,0xd1}, {0x0f,0x01,0xf8},
        {0x0f,0x01,0xc1}, {0x0f,0x09}, {0x0f,0x08}, {0x0f,0x0b}
    };
    for (unsigned i = 0; i < sizeof system / sizeof *system; ++i)
        invalid_form(system[i], sizeof system[i]);
    for (unsigned i = 0; i < 256; ++i) {
        uint8_t lock[] = {0xf0,i};
        uint8_t group[12] = {0x48,0xc7,i};
        uint8_t lea[] = {0x4f,0x8d,i};
        uint8_t vex[] = {0xc4,i,0x7d,0xfe,0xc0};
        uint8_t evex[] = {0x62,0xf1,0xfe,i,0x6f,0x0f};
        invalid_form(lock, sizeof lock);
        if (i & 56) invalid_form(group, sizeof group);
        if (i >= 192) invalid_form(lea, sizeof lea);
        if ((i & 31) != 1) invalid_form(vex, sizeof vex);
        if (i != 0x48) invalid_form(evex, sizeof evex);
    }
    for (unsigned rex = 0x40; rex <= 0x4f; ++rex) {
        uint8_t short_vex[] = {rex,0xc5,0xf8,0x77};
        uint8_t long_vex[] = {rex,0xc4,0xe2,0x7d,0x00,0xc1};
        uint8_t evex[] = {rex,0x62,0xf1,0xfe,0x48,0x6f,0x07};
        invalid_form(short_vex, sizeof short_vex);
        invalid_form(long_vex, sizeof long_vex);
        invalid_form(evex, sizeof evex);
    }
}

/* Exactly 15 bytes including an imm32 after the addressing fields. A
   further legacy prefix must not turn the last byte of the immediate
   into the first byte of a new instruction. Only the model sees these. */
static void immediate_limits(void)
{
    unsigned start = checks, before = controls;
    for (unsigned ext = 0; ext < 4; ++ext)
    for (unsigned mod = 0; mod < 3; ++mod)
    for (unsigned sib = 0; sib < 256; ++sib) {
        unsigned disp = mod == 2 || (!mod && (sib & 7) == 5) ? 4 : mod;
        uint8_t bytes[16];
        unsigned k = 8 - disp;
        memset(bytes, 0x66, k);
        bytes[k++] = 0x48 | ext;
        bytes[k++] = 0xc7;
        bytes[k++] = (mod << 6) | 4;
        bytes[k++] = sib;
        int32_t delta = disp == 4 ? DATA + 128 : disp ? -128 : 0;
        memcpy(bytes + k, &delta, disp);
        int32_t value = (int32_t)sib + INT32_MIN;
        memcpy(bytes + 12, &value, 4);
        Instruction ins;
        assert(x86_decode(bytes + 1, 15, &ins) == STEP && ins.op == MOV);
        assert(ins.length == 15 && ins.sib == sib + 1 && ins.bits == 64);
        assert(ins.modrm == (mod << 6) + 5 && ins.displacement == (uint64_t)delta);
        ++checks;
        for (unsigned n = 0; n < 15; ++n) {
            assert(x86_decode(bytes + 1, n, &ins) == PAGE_FAULT);
            ++controls;
        }
        invalid_form(bytes, sizeof bytes);
        if (mod == 2) {
            reset();
            for (unsigned j = 0; j < 16; ++j) r[j] = j + 1;
            unsigned base = (sib & 7) + 8 * (ext & 1);
            unsigned index = ((sib >> 3) & 7) + 4 * (ext & 2);
            unsigned off = 128 + r[base];
            if (index != RSP) off += r[index] << (sib >> 6);
            int64_t stored = value;
            memcpy(expected + off, &stored, sizeof stored);
            one(bytes + 1, 15, MOV, x.cpu);
        }
        /* Change only the opcode extension, not length or SIB. */
        for (unsigned group = 1; group < 8; ++group) {
            bytes[k - 2] = (mod << 6) | (group << 3) | 4;
            invalid_form(bytes + 1, 15);
        }
    }
    printf("immediate_limits=%u immediate_controls=%u\n", checks-start, controls-before);
}

int main(void)
{
    assert(x86_init(&x, BASE, sizeof mem, mem, pages, END));
    pages[0] = READ | EXEC;
    pages[1] = READ | WRITE;
    reset();
    compact();
    stores();
    effects();
    guards();
    conditions();
    prefixes();
    small_blocks();
    strings();
    compact_guards();
    addressing();
    frame_edges();
    relaxed_targets();
    tuples();
    fetch_edges();
    unsupported();
    sib_matrix();
    legacy_vectors();
    reserved_forms();
    immediate_limits();
    printf("verified_encodings=%u encoding_controls=%u\n", checks, controls);
    return 0;
}
