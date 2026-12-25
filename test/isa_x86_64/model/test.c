#include "x86.h"

#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

#ifdef NDEBUG
#error "Model tests require assertions"
#endif

enum { BASE = 0x400000, DATA = BASE + PAGE, HEAP = DATA + 2 * PAGE, NPAGES = 10 };
static X86 x;
static uint8_t memory[NPAGES * PAGE], perm[NPAGES];
static uint64_t *const r = x.cpu.gpr;
static uint8_t *const data = memory + PAGE;

static void reset(void)
{
    memset(memory, 0, sizeof memory);
    assert(x86_init(&x, BASE, sizeof memory, memory, perm, HEAP));
    perm[0] = READ | EXEC;
    perm[1] = READ | WRITE;
    r[RSP] = DATA + PAGE;
}

#define CODE(...) do { \
    const uint8_t bytes[] = { __VA_ARGS__ }; \
    memcpy(memory, bytes, sizeof bytes); \
    x.cpu.rip = BASE; \
} while (0)
#define RUN(...) do { CODE(__VA_ARGS__); assert(x86_step(&x, NULL) == STEP); } while (0)

static void fault(enum X86Result expected)
{
    Cpu before = x.cpu;
    unsigned defined = x.defined;
    uint8_t bytes[sizeof memory];
    memcpy(bytes, memory, sizeof bytes);
    assert(x86_step(&x, NULL) == expected);
    assert(!memcmp(&x.cpu, &before, sizeof before));
    assert(!memcmp(bytes, memory, sizeof bytes) && x.defined == defined);
}

static void test_faults(void)
{
    reset();
    CODE(0x0f, 0x0b);
    fault(INVALID);
    memset(memory, 0x66, 15);
    fault(INVALID);
    memory[PAGE - 1] = 0x90;
    x.cpu.rip = DATA - 1;
    assert(x86_step(&x, NULL) == STEP && x.cpu.rip == DATA);
    fault(PAGE_FAULT);
    memory[PAGE - 1] = 0x48;
    --x.cpu.rip;
    fault(PAGE_FAULT);
    r[RDI] = BASE;
    CODE(0x48, 0xf7, 0x1f); /* neg qword [rdi] on RX */
    fault(PAGE_FAULT);
    r[RDI] = DATA + 3;
    CODE(0x66, 0x0f, 0xfe, 0x07);
    fault(GENERAL_PROTECTION);
    r[RDI] = DATA + PAGE - 4;
    CODE(0x48, 0x89, 0x07);
    fault(PAGE_FAULT);
    CODE(0xc5, 0xfe, 0x7f, 0x07);
    fault(PAGE_FAULT);
    CODE(0x48, 0x0f, 0x44, 0x07); /* Even a false cmov loads its source. */
    fault(PAGE_FAULT);
    r[RSP] = DATA + 1;
    CODE(0xe8, 0, 0, 0, 0);
    fault(PAGE_FAULT);
    CODE(0x48, 0xf7, 0xfb);
    fault(DIVIDE_ERROR);
    r[RDX] = r[RBX] = -1;
    r[RAX] = INT64_MIN;
    fault(DIVIDE_ERROR);
    CODE(0x48, 0xf7, 0xf3);
    fault(DIVIDE_ERROR);
    x.cpu.mxcsr |= 1 << 15;
    CODE(0xc5, 0xfc, 0x58, 0xc1);
    fault(UNSUPPORTED);
}

/* Independent truth table: signed range tests, unsigned carry/borrow and
   nibble arithmetic, rather than the decoder's sign-bit identities. */
static void exhaustive_byte_flags(void)
{
    reset();
    for (int sub = 0; sub <= 1; ++sub)
    for (int carry = 0; carry <= 1; ++carry)
    for (int a = 0; a < 256; ++a)
    for (int b = 0; b < 256; ++b) {
        int u = a + (sub ? -1 : 1) * (b + carry);
        int n = a % 16 + (sub ? -1 : 1) * (b % 16 + carry);
        int s = (int8_t)a + (sub ? -1 : 1) * ((int8_t)b + carry);
        uint8_t out = u;
        int ones = 0;
        for (unsigned v = out; v; v >>= 1) ones += v & 1;
        unsigned expect = (u < 0 || u > 255 ? CF : 0) | (n < 0 || n > 15 ? AF : 0)
                        | (s < -128 || s > 127 ? OF : 0) | (ones % 2 ? 0 : PF)
                        | (!out ? ZF : 0) | (out & 128 ? SF : 0);
        r[RAX] = a;
        x.cpu.rflags = 0x202 | carry;
        RUN(sub ? 0x1c : 0x14, b);
        assert(r[RAX] == out && x.cpu.rflags == (0x202 | expect));
    }
}

static void test_scalar(void)
{
    reset();
    r[RAX] = UINT64_MAX;
    RUN(0x48, 0x05, 1, 0, 0, 0);
    assert(!r[RAX] && (x.cpu.rflags & STATUS) == (CF | PF | ZF | AF));
    RUN(0x1c, 0x7f); /* sbb al,127 */
    assert(r[RAX] == 128 && (x.cpu.rflags & STATUS) == (CF | AF | SF));
    RUN(0x14, 0xff);
    assert(r[RAX] == 128 && (x.cpu.rflags & STATUS) == (CF | AF | SF));
    RUN(0xf6, 0xd8);
    assert(r[RAX] == 128 && (x.cpu.rflags & STATUS) == (CF | OF | SF));
    RUN(0xb4, 0xfe); /* AH without REX */
    RUN(0x48, 0x0f, 0xbe, 0xc8); /* sign extend al */
    assert(r[RCX] == (uint64_t)-128);
    RUN(0x0f, 0xb6, 0xd4);
    assert(r[RDX] == 254);
    RUN(0x40, 0xb4, 5); /* SPL with REX */
    assert((r[RSP] & 255) == 5 && r[RAX] == 0xfe80);
    RUN(0x49, 0xc7, 0xc1, 0x00, 0, 0, 0x80);
    assert(r[R9] == (uint64_t)INT32_MIN);
    RUN(0x49, 0x69, 0xc1, 0xfe, 0xff, 0xff, 0xff);
    assert(r[RAX] == (UINT64_C(1) << 32) && !(x.cpu.rflags & (CF | OF)));
    assert(x.defined == (CF | OF));
    r[RBX] = 2;
    r[RDX] = 1;
    RUN(0x48, 0xf7, 0xf3);
    assert(r[RAX] == UINT64_C(0x8000000080000000) && !r[RDX] && !x.defined);
    r[RAX] = -15; r[RDX] = -1; r[RBX] = -4;
    RUN(0x48, 0xf7, 0xfb);
    assert(r[RAX] == 3 && r[RDX] == (uint64_t)-3);
    RUN(0x48, 0x83, 0xe8, 1);
    assert(x.defined == STATUS);
    RUN(0x48, 0xc1, 0xe0, 64);
    assert(r[RAX] == 2 && x.defined == STATUS);
    RUN(0xc1, 0xe8, 255);
    assert(!r[RAX] && x.defined == (CF | PF | ZF | SF));
    RUN(0x48, 0x8d, 0x0d, 0xf9, 0xff, 0xff, 0xff);
    assert(r[RCX] == BASE);
    RUN(0x48, 0xc7, 0x05, 0xf5, 0x0f, 0, 0, 42, 0, 0, 0);
    assert(*data == 42); /* RIP-relative base includes the immediate. */
    r[RSP] = DATA + 37;
    RUN(0xff, 0x35, 0xfa, 0x0f, 0, 0);
    RUN(0x8f, 0x44, 0x24, 0x08); /* pop [rsp+8] uses the new stack pointer */
    assert(data[45] == 42);
    RUN(0x6a, 0x80);
    RUN(0x5c);
    assert(r[RSP] == (uint64_t)-128);
    r[RSP] = DATA + PAGE;
    r[R11] = BASE + 0x88;
    RUN(0x41, 0xff, 0xd3);
    assert(x.cpu.rip == r[R11]);
    RUN(0xc2, 8, 0);
    assert(x.cpu.rip == BASE + 3 && r[RSP] == DATA + PAGE + 8);
    RUN(0x41, 0xff, 0xe3);
    assert(x.cpu.rip == r[R11]);
}

static void test_extensions(void)
{
    reset();
    x.cpu.rflags |= CF;
    x.defined &= ~CF;
    r[RAX] = INT64_MAX;
    RUN(0x48, 0xff, 0xc0); /* inc rax: CF and its definedness are unchanged */
    assert(r[RAX] == (UINT64_C(1) << 63) && x.defined == (STATUS & ~CF));
    assert((x.cpu.rflags & (CF | OF | SF)) == (CF | OF | SF));
    RUN(0x48, 0xff, 0xc8);
    assert(r[RAX] == INT64_MAX && (x.cpu.rflags & (CF | OF | SF)) == (CF | OF));

    Vector *v = x.cpu.ymm;
    for (unsigned i = 0; i < 8; ++i) v[0].w[i] = v[1].w[i] = INT16_MIN;
    v[0].q[3] = UINT64_MAX;
    RUN(0x66, 0x0f, 0xf5, 0xc1); /* pmaddwd: the one wrapping input pair */
    for (unsigned i = 0; i < 4; ++i) assert(v[0].d[i] == 0x80000000);
    assert(v[0].q[3] == UINT64_MAX);
    for (unsigned i = 0; i < 8; ++i) v[0].d[i] = i;
    RUN(0xc5, 0xfd, 0x70, 0xd0, 0x1b); /* reverse within each 128-bit half */
    for (unsigned i = 0; i < 8; ++i) assert(v[2].d[i] == (i ^ 3));
    v[3].q[3] = UINT64_MAX;
    RUN(0xc4, 0xe3, 0x7d, 0x39, 0xd3, 1);
    assert(v[3].d[0] == 7 && v[3].d[3] == 4 && !v[3].q[3]);
    r[RDI] = DATA + PAGE - 4;
    RUN(0x66, 0x0f, 0x7e, 0x1f); /* exactly one dword, not a whole vector */
    assert(data[PAGE - 4] == 7);
    ++r[RDI];
    CODE(0x66, 0x0f, 0x7e, 0x1f);
    fault(PAGE_FAULT);
    RUN(0xc5, 0xf8, 0x77);
    assert(v[2].d[0] == 3 && !v[2].q[2] && !v[2].q[3]);
}

static void test_bits(void)
{
    reset();
    r[RAX] = UINT64_MAX;
    RUN(0x66, 0xf3, 0x0f, 0xbc, 0xc1); /* tzcnt ax, cx */
    assert(r[RAX] == UINT64_C(0xffffffffffff0010));
    assert((x.cpu.rflags & (CF | ZF)) == CF && x.defined == (CF | ZF));
    r[R9] = UINT64_C(1) << 63;
    RUN(0xf3, 0x4d, 0x0f, 0xbd, 0xc1); /* lzcnt r8, r9 */
    assert(!r[R8] && (x.cpu.rflags & (CF | ZF)) == ZF);
    r[R11] = UINT64_MAX;
    RUN(0xf3, 0x45, 0x0f, 0xb8, 0xd3); /* popcnt r10d, r11d */
    assert(r[R10] == 32 && x.defined == STATUS && !(x.cpu.rflags & STATUS));
    uint64_t flags = x.cpu.rflags |= CF | OF;
    r[R13] = 1;
    RUN(0xc4, 0x43, 0xfb, 0xf0, 0xe5, 65); /* rorx r12, r13, 65 */
    assert(r[R12] == (UINT64_C(1) << 63));
    r[RBX] = UINT64_MAX;
    r[RCX] = 32;
    RUN(0xc4, 0xe2, 0x71, 0xf7, 0xc3);
    assert(r[RAX] == UINT32_MAX); /* masked 32-bit count */
    r[R10] = 63;
    RUN(0xc4, 0x42, 0xaa, 0xf7, 0xc1);
    assert(r[R8] == UINT64_MAX && x.cpu.rflags == flags);
    CODE(0xc4, 0xe2, 0x75, 0xf7, 0xc3); /* invalid VEX.L */
    fault(INVALID);
}

static void test_packed(void)
{
    reset();
    Vector *v = x.cpu.ymm;
    r[RDI] = DATA + PAGE - 1;
    data[PAGE - 1] = 0xab;
    RUN(0xc4, 0xe2, 0x7d, 0x78, 0x27); /* vpbroadcastb ymm4, [rdi] */
    for (unsigned i = 0; i < 32; ++i) assert(v[4].b[i] == 0xab);
    CODE(0xc4, 0xe2, 0x7d, 0x58, 0x2f); /* vpbroadcastd needs four bytes */
    fault(PAGE_FAULT);
    r[RDI] = DATA + PAGE - 16;
    data[PAGE - 16] = 31;
    for (unsigned i = 0; i < 8; i++) v[2].d[i] = UINT32_MAX;
    RUN(0xc5, 0xed, 0xd2, 0x1f); /* count = low 64 bits of m128 */
    for (unsigned i = 0; i < 8; i++) assert(v[3].d[i] == 1);
    data[PAGE - 16] = 32;
    RUN(0xc5, 0xed, 0xd2, 0x1f);
    for (unsigned i = 0; i < 8; i++) assert(!v[3].d[i]);
    ++r[RDI];
    CODE(0xc5, 0xed, 0xd2, 0x1f);
    fault(PAGE_FAULT);
    CODE(0x0f, 0x38, 0xcc, 0x07); /* legacy SHA operand alignment */
    fault(GENERAL_PROTECTION);

    reset();
    v[0].d[1] = 1;
    v[1].q[3] = UINT64_MAX;
    RUN(0x0f, 0x38, 0xcb, 0xca);
    assert(!v[1].d[0] && v[1].d[1] == 1 && !v[1].d[2] && v[1].d[3] == 1);
    assert(v[1].q[3] == UINT64_MAX); /* legacy SSE preserves the high half */
    v[4].d[0] = 1;
    RUN(0x0f, 0x38, 0xcc, 0xdc);
    assert(v[3].d[3] == 0x02004000);
    v[6].d[2] = 1;
    RUN(0x0f, 0x38, 0xcd, 0xee);
    assert(v[5].d[0] == 0xa000 && v[5].d[2] != 0);
}

static void test_fma(void)
{
    reset();
    Vector *v = x.cpu.ymm;
    /* (1 + 2^-23) * (1 - 2^-23) - 1 is exactly -2^-46, not zero. */
    v[1].d[0] = 0x3f800001;
    v[3].d[0] = 0x3f7ffffe;
    v[2].d[0] = 0xbf800000;
    RUN(0xc4, 0xe2, 0x75, 0xb8, 0xd3);
    assert(v[2].d[0] == 0xa8800000 && x.cpu.mxcsr == 0x1f80);
    uint32_t csr = 0;
    assert(fma32(0x80000000, 0x3f800000, 0x80000000, &csr) == 0x80000000);
    assert(fma32(0x7fc00001, 0x7f800002, 1, &csr) == 0x7fc00001 && csr == 1);
    csr = 0;
    assert(fma32(0x7f800000, 0, 1, &csr) == 0xffc00000 && csr == 1);
    csr = 0;
    assert(fma32(1, 0x3f000000, 0, &csr) == 0 && csr == (2 | 16 | 32));
    x.cpu.mxcsr |= 0x8000;
    CODE(0xc4, 0xe2, 0x75, 0xb8, 0xd3);
    fault(UNSUPPORTED);
}

static int64_t syscall6(uint64_t no, uint64_t a, uint64_t b, uint64_t c,
                        uint64_t d, uint64_t e, uint64_t f)
{
    r[RAX] = no; r[RDI] = a; r[RSI] = b; r[RDX] = c;
    r[R10] = d; r[R8] = e; r[R9] = f;
    CODE(0x0f, 0x05);
    enum X86Result status = x86_step(&x, NULL);
    assert(status == ((no == 60 || no == 231) ? HALT : STEP));
    assert(r[RCX] == BASE + 2 && r[R11] == x.cpu.rflags);
    return r[RAX];
}
#define CALL3(n,a,b,c) syscall6(n,a,b,c,0,0,0)

static void test_files(void)
{
    reset();
    memcpy(x.os.files[0].bytes, "ab", 2);
    x.os.files[0].size = 2;
    assert(CALL3(0, 0, DATA, 3) == 2);
    assert(CALL3(0, 0, DATA, 1) == 0);
    assert(CALL3(1, 1, DATA, 2) == 2 && !memcmp(x.os.files[1].bytes, "ab", 2));
    assert(CALL3(0, 1, DATA, 2) == -EBADF);
    assert(CALL3(1, 2, DATA + PAGE - 1, 2) == 1);
    assert(CALL3(1, 2, HEAP, 1) == -EFAULT);
    assert(CALL3(257, AT_FDCWD, DATA, O_RDONLY) == -ENOENT);
    assert(CALL3(257, AT_FDCWD, HEAP, O_RDONLY) == -EFAULT);
    assert(CALL3(257, AT_FDCWD, DATA, O_CREAT | O_RDWR) == 3);
    assert(CALL3(257, AT_FDCWD, DATA, O_CREAT | O_EXCL) == -EEXIST);
    assert(CALL3(1, 3, DATA, 2) == 2);
    assert(CALL3(3, 3, 0, 0) == 0);
    assert(CALL3(3, 3, 0, 0) == -EBADF);
    assert(CALL3(257, AT_FDCWD, DATA, O_WRONLY | O_APPEND) == 3);
    assert(CALL3(1, 3, DATA + 1, 1) == 1);
    assert(CALL3(257, AT_FDCWD, DATA, O_RDONLY) == 4);
    assert(CALL3(0, 4, BASE, 3) == -EFAULT);
    assert(CALL3(0, 4, DATA + 20, 4) == 3 && !memcmp(data + 20, "abb", 3));
    assert(CALL3(1, 4, DATA, 1) == -EBADF);
    int64_t addr = syscall6(9, 0, PAGE, READ, MAP_PRIVATE, 4, 0);
    assert(addr > 0 && !memcmp(x86_ptr(&x, addr, 4, READ), "abb", 4));
    assert(!x86_ptr(&x, addr, 1, WRITE));
    assert(CALL3(257, AT_FDCWD, DATA, O_TRUNC | O_RDWR) == 5);
    assert(CALL3(0, 5, DATA, 1) == 0);
}

static void test_mapping(void)
{
    reset();
    unsigned flags = MAP_PRIVATE | MAP_ANONYMOUS;
    assert(syscall6(9, 0, 0, 0, flags, -1, 0) == -EINVAL);
    assert(syscall6(9, 0, UINT64_MAX, 0, flags, -1, 0) == -ENOMEM);
    assert(syscall6(9, 0, PAGE, 0, flags, -1, 1) == -EINVAL);
    int64_t addr = syscall6(9, 0, PAGE + 1, READ | WRITE, flags, -1, 0);
    assert(addr == BASE + sizeof memory - 2 * PAGE);
    uint8_t *p = x86_ptr(&x, addr, 2 * PAGE, READ | WRITE);
    assert(p && !x86_ptr(&x, addr, 1, EXEC));
    memset(p, 0xff, 2 * PAGE);
    assert(CALL3(11, addr + 1, PAGE, 0) == -EINVAL);
    assert(CALL3(11, addr, 1, 0) == 0 && !x86_ptr(&x, addr, 1, READ));
    assert(syscall6(9, addr, PAGE, READ, flags, -1, 0) == addr);
    assert(p[0] == 0 && p[PAGE] == 0xff);
    assert(!x86_ptr(&x, addr, 2 * PAGE, WRITE));
    assert(syscall6(9, HEAP + PAGE, PAGE, 0, flags | MAP_FIXED, -1, 0) == HEAP + PAGE);
    assert(CALL3(12, 0, 0, 0) == HEAP);
    assert(CALL3(12, HEAP + 8, 0, 0) == HEAP + 8);
    assert(x86_ptr(&x, HEAP, PAGE, READ | WRITE));
    assert(CALL3(12, HEAP + PAGE + 1, 0, 0) == HEAP + 8); /* collision */
    assert(CALL3(12, HEAP, 0, 0) == HEAP && !x86_ptr(&x, HEAP, 1, READ));
    assert(CALL3(999, 0, 0, 0) == -ENOSYS);
    CALL3(60, 513, 0, 0);
    assert(x.os.exited && x.os.status == 1 && x86_step(&x, NULL) == HALT);
    reset();
    CALL3(231, 42, 0, 0);
    assert(x.os.status == 42 && x.os.exited);
}

int main(void)
{
    test_faults();
    test_scalar();
    test_extensions();
    test_bits();
    test_packed();
    test_fma();
    exhaustive_byte_flags();
    test_files();
    test_mapping();
    puts("scalar, SIMD, memory, fault atomicity and Linux syscall tests passed");
}
