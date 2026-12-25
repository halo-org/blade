#include "a64.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LEN(a) (sizeof(a) / sizeof((a)[0]))
#define RR(op,d,n,m) ((Insn){op,d,n,m,.k=0})
#define IMM(op,d,n,v) ((Insn){op,d,n,.k=(v)})
#define MOV(d,v) IMM(MOVZ,d,0,v)
#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "test.c:%d: %s\n", __LINE__, #expr); exit(1); \
} ++checks; } while (0)
#define DO(i) CHECK(step(&cpu, encode(i)) == NEXT)
static unsigned checks;
static Cpu cpu;
static uint64_t random64(void) {
    static uint64_t x = 0x7230b9d581e;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return x;
}

static void wire(void) {
    const Insn bad[] = {
        {.op=OP_COUNT}, MOV(32,0), MOV(0,65536), MOV(0,-1), {MOVK,.shift=64},
        {MOVK,.shift=1}, RR(ADD,0,32,0), RR(SUB,0,0,32), {ORR,.k=4},
        {CMP,.d=1}, {CSEL,.cond=16}, {BL,.k=1}, {B,.k=-134217732}, {BL,.k=134217728},
        {BCOND,.k=1048576}, {BCOND,.k=-1048580}, {ADR,.k=-1048577}, {ADR,.k=1048576},
        {STR,.k=7}, {LDR,.k=32768}, {LDRB,.k=-1}, {STRQ,.k=17}, {SUBI,.k=4096},
        {SVC,.k=1}, {RET,.m=1}, {EOR,.cond=2}
    };
    for (size_t j = 0; j < LEN(bad); ++j) CHECK(!encode(bad[j]));
    const Insn offsets[] = {
        {B,.k=-134217728}, {BL,.k=134217724}, {BCOND,.k=1048572},
        {BCOND,.k=-1048576}, {ADR,.k=1048575}, {ADR,.k=-1048576}
    };
    Insn result;
    for (size_t j = 0; j < LEN(offsets); ++j) {
        CHECK(decode(encode(offsets[j]), &result) && result.k == offsets[j].k);
    }
    CHECK(!decode(0, &result) && !decode(UINT32_MAX, &result));
    for (int j = 0; j < 100000; ++j) {
        uint32_t word = random64();
        if (decode(word, &result)) CHECK(encode(result) == word);
    }
}

/* Use signed range checks as an independent C11 reference for NZCV.
 * Only convert values representable in int64_t; never evaluate MIN / -1. */
static int64_t signed64(uint64_t x) {
    return x <= INT64_MAX ? (int64_t)x : -1 - (int64_t)~x;
}
static void scalar(uint64_t x, uint64_t y) {
    int64_t a = signed64(x), b = signed64(y);
    int64_t quotient = !b ? 0 : a == INT64_MIN && b == -1 ? INT64_MIN : a/b;
    unsigned s = y % 64;
    uint64_t arithmetic = a >= 0 ? a >> s : -1 - ((-1-a) >> s);
    uint64_t expected[] = {
        [ADD]=x+y, [SUB]=x-y, [ADDS]=x+y, [SUBS]=x-y, [MUL]=x*y,
        [UDIV]=y ? x/y : 0, [SDIV]=quotient, [AND]=x&y, [ORR]=x|y,
        [EOR]=x^y, [LSL]=x<<s, [LSR]=x>>s, [ASR]=arithmetic
    };
    cpu.x[1] = x;
    cpu.x[2] = y;
    cpu.nzcv = 5;
    for (int op = ADD; op <= ASR; ++op) {
        unsigned flags = cpu.nzcv;
        if (op == ADDS || op == SUBS) {
            int carry = op == ADDS ? x > UINT64_MAX-y : x >= y;
            int overflow = op == ADDS
                ? (b > 0 && a > INT64_MAX-b) || (b < 0 && a < INT64_MIN-b)
                : (b > 0 && a < INT64_MIN+b) || (b < 0 && a > INT64_MAX+b);
            flags = (expected[op] > INT64_MAX)*8 + (!expected[op])*4 + carry*2 + overflow;
        }
        DO(RR(op, 0, 1, 2));
        CHECK(cpu.x[0] == expected[op] && cpu.nzcv == flags);
    }
}

static void control(void) {
    DO(MOV(1, 123));
    DO(MOV(2, 234));
    for (int flags = 0; flags < 16; ++flags) {
        int n = !!(flags & 8), z = !!(flags & 4), c = !!(flags & 2), v = flags & 1;
        int use[] = {z,!z,c,!c,n,!n,v,!v,c&&!z,!c||z,n==v,n!=v,!z&&n==v,z||n!=v,1,1};
        cpu.nzcv = flags;
        for (unsigned cond = 0; cond < 16; ++cond) {
            DO(((Insn){CSEL,0,1,2,.cond=cond}));
            CHECK(cpu.x[0] == (use[cond] ? 123u : 234u));
            cpu.pc = 100;
            DO(((Insn){BCOND,.k=-8,.cond=cond}));
            CHECK(cpu.pc == (use[cond] ? 92u : 104u));
        }
    }
    cpu.pc = 400;
    DO(((Insn){BL,.k=-40}));
    CHECK(cpu.pc == 360 && cpu.x[30] == 404);
    DO(((Insn){RET,.n=30}));
    CHECK(cpu.pc == 404);
    DO(((Insn){B,.k=100}));
    CHECK(cpu.pc == 504);
    DO(((Insn){ADR,3,.k=-3}));
    CHECK(cpu.x[3] == 501);
    DO(((Insn){MOVZ,3,.shift=48,.k=0xcafe}));
    DO(((Insn){MOVK,3,.shift=16,.k=0xabcd}));
    CHECK(cpu.x[3] == UINT64_C(0xcafe0000abcd0000));
    cpu.sp = 0x1000;
    DO(RR(ADD,31,3,3));
    CHECK(cpu.sp == 0x1000);
    DO(IMM(ADDSI,31,31,10));
    CHECK(cpu.sp == 0x1000 && cpu.nzcv == 0);
    DO(IMM(SUBSI,1,31,2));
    CHECK(cpu.x[1] == 4094 && cpu.nzcv == 2);
    DO(RR(CMP,0,1,31));
    CHECK(cpu.nzcv == 2);
    DO(RR(SUBS,31,1,1));
    CHECK(cpu.nzcv == 6 && cpu.sp == 0x1000);
}

static void vectors(void) {
    for (int t = 0; t < 128; ++t) {
        uint32_t x[4], y[4];
        for (int j = 0; j < 4; ++j) {
            x[j] = random64(); y[j] = random64();
            put_le(cpu.v[2]+4*j, 4, y[j]);
        }
        for (int op = VADD4S; op <= VEOR16B; ++op) {
            for (int j = 0; j < 4; ++j) put_le(cpu.v[31]+4*j, 4, x[j]);
            DO(RR(op,31,31,2));
            for (int j = 0; j < 4; ++j) {
                uint32_t a = x[j], b = y[j];
                uint32_t ref[] = {a+b,a-b,a*b,a&b,a|b,a^b};
                CHECK(get_le(cpu.v[31]+4*j, 4) == ref[op-VADD4S]);
            }
        }
    }
}

static uint64_t syscall3(unsigned nr, uint64_t a, uint64_t b, uint64_t count) {
    cpu.x[0] = a; cpu.x[1] = b; cpu.x[2] = count; cpu.x[8] = nr;
    DO(((Insn){.op=SVC}));
    return cpu.x[0];
}

static void memory(void) {
    uint8_t elf[256];
    Insn spin[] = {{.op=B}};
    size_t n = emit_elf(elf, sizeof elf, spin, 1, NULL, 0);
    CHECK(n && load_elf(&cpu, elf, n));
    CHECK(run(&cpu, 100) == LIMIT && cpu.pc == BASE+HEADER);
    CHECK(step(&cpu, 0) == BAD_WORD && cpu.pc == BASE+HEADER);
    cpu.pc++;
    CHECK(run(&cpu, 1) == BAD_PC);
    cpu.pc = BASE+HEADER;
    cpu.x[1] = BASE;
    CHECK(step(&cpu, encode(IMM(STR,0,1,0))) == BAD_ADDR);
    cpu.x[1] = BASE + PAGE;
    CHECK(step(&cpu, encode(IMM(LDR,0,1,0))) == BAD_ADDR);
    DO(IMM(SUBI,31,31,32));
    CHECK(cpu.sp == BASE+MEMORY-32);
    cpu.x[1] = UINT64_C(0x1122334455667788);
    DO(IMM(STR,1,31,8));
    DO(IMM(LDRB,2,31,9));
    CHECK(cpu.x[2] == 0x77);
    DO(IMM(STRB,31,31,9));
    DO(IMM(LDR,2,31,8));
    CHECK(cpu.x[2] == UINT64_C(0x1122334455660088));
    DO(IMM(LDRQ,31,31,0));
    DO(IMM(STRQ,31,31,16));
    CHECK(!memcmp(cpu.mem+MEMORY-32, cpu.mem+MEMORY-16, 16));
    ++cpu.sp;
    CHECK(step(&cpu, encode(IMM(LDR,1,31,0))) == BAD_ADDR);
    --cpu.sp;
    cpu.x[1] = BASE + MEMORY - 4;
    CHECK(step(&cpu, encode(IMM(STR,0,1,0))) == BAD_ADDR);
    cpu.x[1] = UINT64_MAX;
    CHECK(step(&cpu, encode(IMM(LDR,0,1,0))) == BAD_ADDR);

    cpu.x[3] = 0x22; cpu.x[4] = UINT64_MAX; cpu.x[5] = 0;
    CHECK(syscall3(222,0,0,3) == (uint64_t)-22);
    CHECK(syscall3(222,0,UINT64_MAX,3) == (uint64_t)-12);
    uint64_t addr = syscall3(222,0,PAGE+1,3);
    CHECK(addr == BASE+PAGE && cpu.map_end == PAGE*3);
    memcpy(cpu.in, "blade", 5); cpu.in_len = 5;
    CHECK(syscall3(63,0,BASE,5) == (uint64_t)-14);
    CHECK(syscall3(63,0,addr,9) == 5);
    CHECK(syscall3(63,0,addr,1) == 0);
    CHECK(syscall3(64,1,addr,5) == 5 && !memcmp(cpu.out, "blade", 5));
    CHECK(syscall3(64,2,addr,3) == 3 && !memcmp(cpu.err, "bla", 3));
    CHECK(syscall3(64,4,addr,1) == (uint64_t)-9);
    CHECK(syscall3(64,1,addr,UINT64_MAX) == (uint64_t)-14);
    CHECK(syscall3(65,1,addr,5) == (uint64_t)-38);
    CHECK(!emit_elf(elf, HEADER+3, spin, 1, NULL, 0));
    CHECK(!emit_elf(elf, sizeof elf, spin, SIZE_MAX, NULL, 0));
    CHECK(!load_elf(&cpu, elf, n-1));
    elf[18] = 62;
    CHECK(!load_elf(&cpu, elf, n));
}

static void example(const char *path, Insn *text, size_t count,
                    const uint8_t *data, size_t bytes, int code) {
    uint8_t image[1024];
    size_t len = emit_elf(image, sizeof image, text, count, data, bytes);
    CHECK(len && load_elf(&cpu, image, len));
    CHECK(run(&cpu, 10000) == EXITED && cpu.status == code);
    CHECK(cpu.sp == BASE+MEMORY);
    FILE *file = fopen(path, "wb");
    CHECK(file && fwrite(image, 1, len, file) == len && !fclose(file));
    printf("%s bytes=%zu exit=%d\n", path, len, code);
}

static void programs(void) {
    Insn hello[] = {
        MOV(0,1), {ADR,1,.k=28}, MOV(2,6), MOV(8,64), {.op=SVC},
        MOV(0,0), MOV(8,94), {.op=SVC}
    };
    example("hello.elf", hello, LEN(hello), (const uint8_t *)"hello\n", 6, 0);
    CHECK(cpu.out_len == 6 && !memcmp(cpu.out, "hello\n", 6));

    Insn fib[] = {
        MOV(0,10), {BL,.k=12}, MOV(8,94), {.op=SVC},
        /* fib(n) at instruction 4. Return n for n < 2. */
        {CMPI,.n=0,.k=2}, {BCOND,.cond=CC,.k=(19-5)*4},
        IMM(SUBI,31,31,16), IMM(STR,30,31,8), IMM(STR,0,31,0),
        IMM(SUBI,0,0,1), {BL,.k=(4-10)*4},
        IMM(LDR,1,31,0), IMM(STR,0,31,0), IMM(SUBI,0,1,2), {BL,.k=(4-14)*4},
        IMM(LDR,1,31,0), RR(ADD,0,0,1), IMM(LDR,30,31,8), IMM(ADDI,31,31,16),
        {RET,.n=30}
    };
    example("fib.elf", fib, LEN(fib), NULL, 0, 55);

    uint8_t array[8*8];
    for (int j = 0; j < 8; ++j) put_le(array+8*j, 8, j+1);
    Insn sum[] = {
        {ADR,1,.k=40}, MOV(2,8), MOV(0,0), IMM(LDR,3,1,0), RR(ADD,0,0,3),
        IMM(ADDI,1,1,8), IMM(SUBSI,2,2,1), {BCOND,.cond=NE,.k=-16},
        MOV(8,94), {.op=SVC}
    };
    example("sum.elf", sum, LEN(sum), array, sizeof array, 36);
}

int main(void) {
    wire();
    uint64_t boundary[] = {0, 1, 2, 63, 64, 65, INT64_MAX, (uint64_t)INT64_MIN, UINT64_MAX};
    for (size_t i = 0; i < LEN(boundary); ++i)
        for (size_t j = 0; j < LEN(boundary); ++j) scalar(boundary[i], boundary[j]);
    for (int j = 0; j < 10000; ++j) {
        uint64_t x = random64();
        scalar(x, random64());
    }
    control();
    vectors();
    memory();
    programs();
    if (checks < 273374) { fputs("model coverage regressed\n", stderr); return 1; }
    printf("instructions_modeled=%d assertions_passed=%u\n", OP_COUNT, checks);
}
