/* Instruction contracts for the native backends, independent of TVal.
   Only the model sees malformed code. In particular, an ISA-valid change
   of register, width or branch target can still violate a Blade contract. */
#include "model/x86.h"
#include "enc/x64.h"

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
    Cpu before = x.cpu;
    for (unsigned k = 1; k < n; ++k) {
        memcpy(mem + PAGE - k, bytes, k);
        x.cpu.rip = DATA - k;
        assert(x86_step(&x, NULL) == PAGE_FAULT && x.cpu.rip == DATA - k);
        assert(!memcmp(r, before.gpr, sizeof before.gpr) && x.cpu.rflags == before.rflags);
        ++controls;
    }
    x.cpu = before;
}

static int same_state(const Cpu *want)
{
    return !memcmp(want->gpr, r, sizeof want->gpr) &&
           !memcmp(want->ymm, x.cpu.ymm, sizeof want->ymm) &&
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

static void unsupported(void)
{
    /* Either invalid or outside the modeled ISA subset. Never execute
       these sequences natively or assume the hardware would fault. */
    static const uint8_t bad[][8] = {
        {0x48,0xc7,8,1}, {0x4c,0x8d,0xc0}, {0x48,0x0f,0xa3,1},
        {0xf2,0x48,0xa7}, {0xf3,0xa7}, {0x48,0xf3,0xa7}, {0xf3,0x48,0xa6},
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
    unsupported();
    printf("verified_encodings=%u encoding_controls=%u\n", checks, controls);
    return 0;
}
