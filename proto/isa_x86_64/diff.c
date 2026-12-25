#include "x86.h"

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
        for (unsigned k = 0; k < 8; ++k)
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
    unsigned n;
} Sequence;

static void emit(Sequence *s, uint64_t bytes, unsigned n)
{
    if (n > 8 || n > sizeof s->code - s->n) abort();
    memcpy(s->code + s->n, &bytes, n);
    s->n += n;
}
#define B(...) do { \
    const uint8_t b_[] = { __VA_ARGS__ }; \
    for (size_t i_ = 0; i_ < sizeof b_; ++i_) emit(s, b_[i_], 1); \
} while (0)

static void prefix(Sequence *s, unsigned w, unsigned reg, unsigned rm)
{
    if (w == 16) B(0x66);
    unsigned rex = 0x40 | (w == 64 ? 8 : 0) | ((reg >> 3) << 2) | (rm >> 3);
    if (rex != 0x40 || (w == 8 && (random64() & 1))) B(rex);
}

static unsigned mod(unsigned reg, unsigned rm)
{
    return 0xc0 | ((reg & 7) << 3) | (rm & 7);
}

static void vector_op(Sequence *s, unsigned vex)
{
    static const uint8_t op[] = { 0xfe, 0xd4, 0xef, 0xdb, 0xeb, 0x74, 0xd7, 0x58,
                                  0x59, 0x58, 0x59, 0x6f, 0x7f };
    unsigned code = PICK(op), src = random64() % 16, dst = random64() % 16;
    int move = code == 0x6f || code == 0x7f;
    unsigned pp = move ? 2 : code == 0x58 || code == 0x59 ? 0 : 1;
    unsigned left = move || code == 0xd7 ? 0 : random64() % 16;
    if (vex) {
        unsigned l = (random64() & 1) << 2;
        unsigned v = ((left ^ 15) << 3) | l | pp;
        if (src < 8 && (random64() & 1)) B(0xc5, v | (dst < 8 ? 0x80 : 0));
        else B(0xc4, 0x41 | (dst < 8 ? 0x80 : 0) | (src < 8 ? 32 : 0), v);
    } else {
        if (pp) B(pp == 2 ? 0xf3 : 0x66);
        prefix(s, 32, dst, src);
        B(0x0f);
    }
    B(code, mod(dst, src));
}

/* Only bounded, generated sequences are executed. Data and control-flow
   addresses come from the harness, never from a file or outside program. */
static void generate(Sequence *s, unsigned index)
{
    unsigned w = 8u << (random64() % 4), r = random64() % 16, t = random64() % 16;
    unsigned cc = random64() % 16;
    uint64_t *g = initial.gpr;
    switch (index % 4096) {
    case 40: B(0xf9, 0x48, 0xff, 0xc0, 0x41, 0xfe, 0xc9, 0x4c, 0x87, 0xc0); return;
    case 41: B(0xf8, 0x48, 0xd3, 0xd0, 0xd0, 0xdf); return;
    case 42: B(0x48, 0x98, 0x48, 0x99, 0xc5, 0xf8, 0x77); return;
    case 43: g[RBP] = (uintptr_t)arena + 2048; B(0xc9); return;
    }
    switch (index % 16) {
    case 0: case 1: case 2: {
        unsigned n = 2 + random64() % 7;
        for (unsigned i = 0; i < n; ++i) {
            unsigned op = random64() % 8;
            t = random64() % 16;
            if (random64() % 3) {
                prefix(s, w, r, t);
                B((op << 3) | (w != 8) | (random64() & 2), mod(r, t));
            } else {
                int small = w == 8 || (random64() & 1);
                prefix(s, w, op, r);
                B(w == 8 ? 0x80 : small ? 0x83 : 0x81, mod(op, r));
                emit(s, sample(), small ? 1 : w == 16 ? 2 : 4);
            }
            r = t;
        }
        break;
    }
    case 3: {
        static const unsigned shifts[] = {0, 1, 4, 5, 7};
        unsigned group = PICK(shifts);
        unsigned mode = random64() % 3;
        prefix(s, w, 0, r);
        B(0xf6 | (w != 8), mod(2 + (random64() & 1), r));
        prefix(s, w, 0, r);
        B((mode == 0 ? 0xc0 : mode == 1 ? 0xd0 : 0xd2) | (w != 8), mod(group, r));
        if (!mode) B(sample());
        break;
    }
    case 4:
        prefix(s, w, 0, r);
        B(0xf6 | (w != 8), mod(4 + (random64() & 1), r));
        B(0x0f, 0x92, 0xc3, 0x0f, 0x90, 0xc1); /* setc bl; seto cl */
        break;
    case 5: {
        int sign = random64() & 1;
        /* Double-width dividend is a sign/zero extension. Divisor >= 2. */
        g[RBX] = (sample() & 0x3f) + 2;
        if (sign && (random64() & 1)) g[RBX] = -g[RBX];
        uint64_t high = sign && (g[RAX] >> (w - 1) & 1) ? UINT64_MAX : 0;
        if (w == 8) g[RAX] = (g[RAX] & ~UINT64_C(0xff00)) | (high & 0xff00);
        else g[RDX] = high;
        prefix(s, w, 0, RBX);
        B(0xf6 | (w != 8), mod(6 + sign, RBX));
        B(0x49, 0x89, 0xc3); /* mov r11,rax */
        break;
    }
    case 6:
        if (w == 8) w = 64;
        prefix(s, w, r, t);
        B(0x0f, 0xaf, mod(r, t));
        prefix(s, w, t, r);
        B(0x6b, mod(t, r), sample());
        break;
    case 7:
        g[RDI] = (uintptr_t)arena + 256;
        g[R12] = random64() % 128;
        B(0x4e, 0x8d, 0x54, 0xe7, 0xe1); /* lea r10,[rdi+r12*8-31] */
        prefix(s, w, r, R10);
        B(0x88 | (w != 8), ((r & 7) << 3) | 2);
        B(0x49, 0x83, 0x02, sample(), 0x49, 0x8b, 0x32);
        break;
    case 8:
        B(0x41, 0x54, 0x58);                     /* push r12; pop rax */
        B(0xe8, 2, 0, 0, 0, 0xeb, 4);           /* call f; jmp end */
        B(0x48, 0x11, 0xd8, 0xc3);              /* f: adc rax,rbx; ret */
        break;
    case 9:
        B(0x48, 0x39, 0xd8, 0x0f, 0x90 + cc, 0xc1);
        B(0x4c, 0x0f, 0x40 + cc, 0xd2, 0x70 + cc, 3, 0x48, 0x29, 0xf0);
        break;
    case 10: case 11: case 12:
        for (unsigned i = 0; i < 4; ++i) vector_op(s, index % 16 != 10);
        break;
    case 13:
        g[RDI] = (uintptr_t)arena + 1 + random64() % 3600;
        B(0xf3, 0x44, 0x0f, 0x6f, 0x07, 0xf3, 0x44, 0x0f, 0x7f, 0x47, 16);
        B(0xc5, 0xfe, 0x6f, 0x17, 0xc5, 0xed, 0xfe, 0x4f, 32,
          0xc5, 0xfe, 0x7f, 0x4f, 64, 0xc5, 0xfd, 0xd7, 0xd9);
        break;
    case 14:
        B(0x90, 0x0f, 0xb6, mod(t, r), 0x4c, 0x0f, 0xbf, mod(r, t));
        B(0x48, 0x63, 0xd0, 0x48, 0x85, 0xca);
        break;
    case 15:
        if (index == 15) {
            /* Controlled write(-1, NULL, 0) returns -EBADF, preserving flags. */
            g[RAX] = 1; g[RDI] = -1; g[RSI] = g[RDX] = 0;
            B(0x90, 0x0f, 0x05);
        } else {
            B(0x48, 0xb8);
            emit(s, sample(), 8);
            B(0x48, 0x01, 0xd8, 0x49, 0x11, 0xd1, 0x48, 0x19, 0xf0);
        }
        break;
    }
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
        enum X86Op op;
        if (k == 64 || x86_step(&x, &op) != STEP) fail(index, s, "step");
        ++coverage[op];
    }
    run_native();
    compare(index, s);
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
            emit(&seq, 0xc83948, 3);
            if (!check(i, &seq, data)) fail(i, &seq, "undefined flags");
        }
        ++passed;
    }
    for (unsigned op = 0; op < OP_COUNT; ++op) {
        if (!coverage[op]) {
            fprintf(stderr, "untested opcode %u\n", op);
            exit(1);
        }
    }
    printf("instructions_modeled=%u diff_tests_run=%u diff_mismatches=%u\n",
           (unsigned)OP_COUNT, passed, mismatches);
}

int main(int argc, char **argv)
{
    if (!__builtin_cpu_supports("avx2")) {
        fprintf(stderr, "AVX2 hardware required\n");
        return 1;
    }
    unsigned count = argc > 1 ? strtoul(argv[1], NULL, 0) : 32768;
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
