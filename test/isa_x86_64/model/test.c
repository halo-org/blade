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
#define FAULT(result, ...) do { CODE(__VA_ARGS__); fault(result); } while (0)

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
    FAULT(INVALID, 0x0f, 0x0b);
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
    FAULT(PAGE_FAULT, 0x48, 0xf7, 0x1f); /* neg qword [rdi] on RX */
    r[RDI] = DATA + 3;
    FAULT(GENERAL_PROTECTION, 0x66, 0x0f, 0xfe, 0x07);
    r[RDI] = DATA + PAGE - 4;
    FAULT(PAGE_FAULT, 0x48, 0x89, 0x07);
    FAULT(PAGE_FAULT, 0xc5, 0xfe, 0x7f, 0x07);
    FAULT(PAGE_FAULT, 0x48, 0x0f, 0x44, 0x07); /* Even a false cmov loads its source. */
    r[RSP] = DATA + 1;
    FAULT(PAGE_FAULT, 0xe8, 0, 0, 0, 0);
    FAULT(DIVIDE_ERROR, 0x48, 0xf7, 0xfb);
    r[RDX] = r[RBX] = -1;
    r[RAX] = INT64_MIN;
    fault(DIVIDE_ERROR);
    FAULT(DIVIDE_ERROR, 0x48, 0xf7, 0xf3);
    x.cpu.mxcsr |= 1 << 15;
    FAULT(UNSUPPORTED, 0xc5, 0xfc, 0x58, 0xc1);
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
        int sign = sub ? -1 : 1;
        int u = a + sign * (b + carry);
        int n = a % 16 + sign * (b % 16 + carry);
        int s = (int8_t)a + sign * ((int8_t)b + carry);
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
    FAULT(PAGE_FAULT, 0x66, 0x0f, 0x7e, 0x1f);
    RUN(0xc5, 0xf8, 0x77);
    assert(v[2].d[0] == 3 && !v[2].q[2] && !v[2].q[3]);
}

static void test_copy_restart(void)
{
    reset();
    r[RDI] = DATA + PAGE - 2;
    r[RSI] = DATA;
    r[RCX] = 3;
    memcpy(data, "abc", 3);
    CODE(0xf3, 0xa4);
    assert(x86_step(&x, NULL) == PAGE_FAULT && x.cpu.rip == BASE);
    assert(r[RCX] == 1 && r[RDI] == DATA + PAGE && r[RSI] == DATA + 2);
    assert(!memcmp(data + PAGE - 2, "ab", 2));
    perm[2] = WRITE;
    assert(x86_step(&x, NULL) == STEP && x.cpu.rip == BASE + 2);
    assert(!r[RCX] && !memcmp(data + PAGE - 2, "abc", 3));
    x.cpu.rflags |= 1 << 10;
    r[RDI] = DATA;
    r[RCX] = 2;
    r[RAX] = 0x1fe;
    CODE(0xf3, 0xaa);
    assert(x86_step(&x, NULL) == PAGE_FAULT && x.cpu.rip == BASE);
    assert(r[RCX] == 1 && r[RDI] == DATA - 1 && *data == 0xfe);
    fault(PAGE_FAULT);
    r[RCX] = 0;
    RUN(0xf3, 0xaa);
    RUN(0xf3, 0xa4);
    assert(r[RDI] == DATA - 1 && (x.cpu.rflags & (1 << 10)));
}

static void test_vector_edges(void)
{
    reset();
    Vector *v = x.cpu.ymm;
    memset(v, 0x5a, sizeof x.cpu.ymm);
    memset(x.cpu.upper, 0x77, sizeof x.cpu.upper);
    memset(data + PAGE - 64, 0xab, 64);
    r[RDI] = DATA + PAGE - 4;
    RUN(0x66,0x0f,0x6e,0x07); /* Legacy MOVD clears bits 127:32 only. */
    assert(v[0].d[0] == 0xabababab && !v[0].d[1] && !v[0].q[1] && v[0].b[16] == 0x5a);
    RUN(0xc5,0xf9,0x6e,0x07);
    assert(v[0].d[0] == 0xabababab && !v[0].q[2] && !x.cpu.upper[0].q[0]);
    ++r[RDI];
    FAULT(PAGE_FAULT, 0x66,0x0f,0x6e,0x07);
    r[RDI] = DATA + PAGE - 16;
    RUN(0xc4,0xe2,0x7d,0x5a,0x07);
    assert(v[0].b[31] == 0xab);
    ++r[RDI];
    FAULT(PAGE_FAULT, 0xc4,0xe2,0x7d,0x5a,0x07);
    r[RDI] = DATA + PAGE - 8;
    RUN(0x62,0xf2,0xfd,0x48,0x59,0x07);
    assert(x.cpu.upper[0].b[31] == 0xab);
    ++r[RDI];
    FAULT(PAGE_FAULT, 0x62,0xf2,0xfd,0x48,0x59,0x07);
    r[RDI] = DATA + PAGE - 63;
    FAULT(PAGE_FAULT, 0x62,0xf1,0xfe,0x48,0x6f,0x0f);
    r[RDI] = DATA + PAGE;
    x.cpu.k[1] = 0xff00;
    RUN(0x62,0xf2,0xfd,0x49,0x8b,0x0f); /* No active lanes. */
    r[RDI] -= 16;
    x.cpu.k[1] = 0x81;
    RUN(0x62,0xf2,0xfd,0x49,0x8b,0x0f);
    assert(data[PAGE - 16] == 0x5a && data[PAGE - 1] == 0x77);
    x.cpu.k[1] = 0x83;
    FAULT(PAGE_FAULT, 0x62,0xf2,0xfd,0x49,0x8b,0x0f);

    /* Shuffle indices never cross a 128-bit lane. Bit 7 zeros a byte,
       bits 6:4 are ignored. Packed shifts saturate rather than wrapping. */
    for (unsigned i = 0; i < 32; ++i) v[1].b[i] = 1 + i;
    for (unsigned count = 0; count < 256; ++count) {
        memset(&v[2], count, sizeof v[2]);
        RUN(0xc4,0xe2,0x75,0x00,0xfa);
        assert(v[7].b[0] == (count < 128 ? 1 + count % 16 : 0));
        assert(v[7].b[31] == (count < 128 ? 17 + count % 16 : 0));
        RUN(0xc5,0xcd,0x71,0xd1,count);
        assert(v[6].w[0] == (count >= 16 ? 0 : 0x201 >> count));
        v[2].d[0] = UINT32_MAX;
        RUN(0x66,0x0f,0x72,0xd2,count);
        assert(v[2].d[0] == (count >= 32 ? 0 : UINT32_MAX >> count));
    }
    r[RAX] = 0;
    RUN(0x0f,0xbc,0xc0);
    assert(x.defined == ZF && (x.cpu.rflags & ZF));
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

static void test_probes(void)
{
    reset();
    RUN(0xf9);
    assert(x.cpu.rflags == 0x203 && x.defined == STATUS);
    reset();
    /* Only subleaf zero of the structured extended features is modeled. */
    r[RAX] = 7;
    r[RCX] = 1;
    FAULT(UNSUPPORTED, 0x0f,0xa2);
    r[RCX] = 0;
    FAULT(INVALID, 0x0f,0x01,0xd0);
    x.cpuid[1][2] = 1u << 27;
    x.xcr0 = UINT64_C(0x1234567887654321);
    r[RAX] = 1;
    RUN(0x0f,0xa2);
    assert(r[RCX] == (1u << 27));
    FAULT(UNSUPPORTED, 0x0f,0x01,0xd0);
    r[RCX] = 0;
    RUN(0x0f,0x01,0xd0);
    assert(r[RAX] == 0x87654321 && r[RDX] == 0x12345678);
    assert(x.cpu.rflags == 0x202 && x.defined == STATUS);
}

static void test_string_faults(void)
{
    reset();
    r[RSI] = DATA;
    r[RDI] = DATA + PAGE - 12;
    r[RCX] = 2;
    for (unsigned i = 0; i < 16; ++i) data[i] = i + 1;
    CODE(0xf3,0x48,0xa5);
    assert(x86_step(&x, NULL) == PAGE_FAULT && x.cpu.rip == BASE);
    assert(r[RSI] == DATA + 8 && r[RDI] == DATA + PAGE - 4 && r[RCX] == 1);
    assert(!memcmp(data, data + PAGE - 12, 8));
    for (unsigned i = PAGE - 4; i < PAGE; ++i) assert(!data[i]);
    perm[2] = WRITE;
    assert(x86_step(&x, NULL) == STEP && r[RCX] == 0 && r[RDI] == DATA + PAGE + 4);
    assert(!memcmp(data, data + PAGE - 12, 16));
    r[RDI] = DATA + PAGE - 2;
    r[RCX] = 4;
    r[RAX] = 0x42;
    x.cpu.rflags |= CF | ZF;
    CODE(0xf2,0xae);
    assert(x86_step(&x, NULL) == PAGE_FAULT && x.cpu.rip == BASE);
    assert(r[RDI] == DATA + PAGE && r[RCX] == 2 && x.cpu.rflags == (0x202 | CF | ZF));
    data[PAGE] = 0x42;
    perm[2] = READ;
    assert(x86_step(&x, NULL) == STEP && r[RCX] == 1 && (x.cpu.rflags & ZF));
    r[RCX] = 0;
    r[RDI] = UINT64_MAX;
    RUN(0xf3,0x48,0xab);
    assert(r[RDI] == UINT64_MAX);
    FAULT(PAGE_FAULT, 0x48,0xab);
    r[RSI] = UINT64_MAX;
    FAULT(PAGE_FAULT, 0xac);
}

static void test_scalar_float(void)
{
    reset();
    r[RAX] = UINT64_C(0x8000000000000000);
    RUN(0xf3,0x48,0x0f,0x2a,0xc0);
    assert(x.cpu.ymm[0].d[0] == 0xdf000000 && x.cpu.mxcsr == 0x1f80);
    r[RAX] = 16777217;
    RUN(0xf3,0x0f,0x2a,0xc0);
    assert(x.cpu.ymm[0].d[0] == 0x4b800000 && x.cpu.mxcsr == 0x1fa0);
    r[RDI] = DATA + PAGE - 4;
    RUN(0xf3,0x0f,0x5e,0x07);
    assert(x.cpu.ymm[0].d[0] == 0x7f800000 && x.cpu.mxcsr == 0x1fa4);
    FAULT(PAGE_FAULT, 0xf3,0x48,0x0f,0x2a,0x07);
    ++r[RDI];
    FAULT(PAGE_FAULT, 0xf3,0x0f,0x58,0x07);
    x.cpu.mxcsr = 0x9f80;
    FAULT(UNSUPPORTED, 0xf3,0x0f,0x5e,0xc1);
}

int main(void)
{
    test_faults();
    test_scalar();
    test_extensions();
    test_copy_restart();
    test_vector_edges();
    test_probes();
    test_string_faults();
    test_scalar_float();
    exhaustive_byte_flags();
    test_files();
    test_mapping();
    puts("scalar, SIMD, memory, fault atomicity and Linux syscall tests passed");
}
