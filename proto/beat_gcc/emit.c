#include "emit.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

XCode code;
static XLabel targets[256], *failure;
XLabel *label(void) {
    static unsigned n;
    if (n == sizeof targets / sizeof *targets) abort();
    return &targets[n++];
}

enum { START = 0, END = 8, REPEATS = 16, CLOCK = 24, TIME = 40, OUTPUT = 48 };
static XRM slot(int off) { return xm(SP, off); }

static void syscall_checked(int nr) {
    imm(AX, nr);
    x_simple(&code, X_SYSCALL);
    alu(X_TEST, AX, AX);
    jump(X_S, failure);
}

static void clock_ns(void) {
    imm(DI, 1); /* CLOCK_MONOTONIC */
    lea(SI, slot(CLOCK));
    syscall_checked(228);
    x_imuli(&code, 64, AX, slot(CLOCK), 1000000000);
    x_alu(&code, X_ADD, 64, AX, slot(CLOCK + 8), 0);
}

/* SplitMix64 or ascending bytes, exactly as in bench/ref_c. */
static void prepare(int sha) {
    XLabel *loop = label();
    load(DI, slot(START));
    load(SI, slot(END));
    if (sha) {
        clear(AX);
        bind(loop);
        x_alu(&code, X_MOV, 8, AX, xm(DI, 0), 1);
        add(AX, 1);
    } else {
        x_imm(&code, X_MOV, 64, xr(R8), (int64_t)UINT64_C(0x9e3779b97f4a7c15));
        x_imm(&code, X_MOV, 64, xr(R9), (int64_t)UINT64_C(0xbf58476d1ce4e5b9));
        x_imm(&code, X_MOV, 64, xr(R10), (int64_t)UINT64_C(0x94d049bb133111eb));
        imm(CX, 1);
        bind(loop);
        alu(X_ADD, CX, R8);
        mov(AX, CX);
        const int shift[] = {30, 27, 31};
        for (int i = 0; i < 3; i++) {
            mov(DX, AX);
            x_shift(&code, X_SHR, 64, xr(DX), shift[i]);
            alu(X_XOR, AX, DX);
            if (i < 2) x_imul(&code, 64, AX, xr(R9 + i));
        }
        store(xm(DI, 0), AX);
    }
    add(DI, sha ? 1 : 8);
    cmp(DI, SI);
    near(X_B, loop);
}

static void check_sorted(void) {
    XLabel *loop = label();
    load(DI, slot(START));
    load(SI, slot(END));
    x_imm(&code, X_MOV, 64, xr(R8), INT64_C(1099511628211));
    clear(AX);
    clear(CX);
    bind(loop);
    load(DX, xm(DI, 0));
    cmp(DX, CX);
    jump(X_B, failure);
    mov(CX, DX);
    alu(X_XOR, AX, DX);
    x_imul(&code, 64, AX, xr(R8));
    add(DI, 8);
    cmp(DI, SI);
    near(X_B, loop);
    store(slot(OUTPUT), AX);
}

/* In filter mode use arbitrary stdin and emit the full kernel output. */
static void read_input(int sha, int limit) {
    XLabel *read = label();
    load(SI, slot(START));
    imm(DX, limit + 1);
    clear(DI);
    bind(read);
    syscall_checked(0);
    alu(X_ADD, SI, AX);
    alu(X_SUB, DX, AX);
    jump(X_E, failure);
    alu(X_TEST, AX, AX);
    near(X_NE, read);
    if (!sha) {
        x_imm(&code, X_TEST, 64, xr(SI), 7);
        jump(X_NE, failure);
    }
    store(slot(END), SI);
}

static void write_all(void) {
    XLabel *write = label(), *done = label();
    imm(DI, 1);
    alu(X_TEST, DX, DX);
    near(X_E, done);
    bind(write);
    syscall_checked(1);
    jump(X_E, failure);
    alu(X_ADD, SI, AX);
    alu(X_SUB, DX, AX);
    near(X_NE, write);
    bind(done);
}

static void program(int sha, int filter, unsigned cutoff, unsigned block, int portable) {
    const int bytes = sha ? 64 * 1024 * 1024 : 8000000;
    XLabel *kernel = label(), *repeat = label(), *exit = label();
    failure = label();
    add(SP, -96);
    clear(DI);
    imm(SI, bytes + 128);
    imm(DX, 3);    /* mmap: RW, anonymous private, non-executable */
    imm(R10, 34);
    x_imm(&code, X_MOV, 64, xr(R8), -1);
    clear(R9);
    syscall_checked(9);
    store(slot(START), AX);
    if (filter) read_input(sha, bytes);
    else {
        add(AX, bytes);
        store(slot(END), AX);
        x_imm(&code, X_MOV, 32, slot(REPEATS), 6);
        bind(repeat);
        prepare(sha);
        clock_ns();
        store(slot(TIME), AX);
    }
    load(DI, slot(START));
    load(SI, slot(END));
    lea(DX, slot(OUTPUT));
    jump(X_CALL, kernel);
    if (!filter) {
        clock_ns();
        x_alu(&code, X_SUB, 64, AX, slot(TIME), 0);
        store(slot(TIME), AX);
        if (!sha) check_sorted();
        lea(SI, slot(TIME));
        imm(DX, sha ? 40 : 16);
    } else if (sha) {
        lea(SI, slot(OUTPUT));
        imm(DX, 32);
    } else {
        load(SI, slot(START));
        load(DX, slot(END));
        alu(X_SUB, DX, SI);
    }
    write_all();
    if (!filter) {
        x_unary(&code, X_DEC, 32, slot(REPEATS));
        jump(X_NE, repeat);
    }
    clear(DI);
    near(X_JMP, exit);
    bind(failure);
    imm(DI, 1);
    bind(exit);
    imm(AX, 60);
    x_simple(&code, X_SYSCALL);
    bind(kernel);
    if (sha) emit_sha(portable);
    else emit_sort(cutoff, block);
}

static unsigned parameter(const char *s, unsigned maximum) {
    char *end;
    unsigned long n = strtoul(s, &end, 10);
    if (!*s || *end || n > maximum) exit(2);
    return (unsigned)n;
}

int main(int argc, char **argv) {
    if (argc < 3 || argc > 5) return 2;
    int sha = !strcmp(argv[1], "sha256"), portable = !strcmp(argv[1], "scalar");
    int filter = !strcmp(argv[2], "filter");
    if (!sha && !portable && strcmp(argv[1], "quicksort")) return 2;
    if (!filter && strcmp(argv[2], "bench")) return 2;
    if ((sha || portable) && argc != 3) return 2;
    unsigned cutoff = argc >= 4 ? parameter(argv[3], 128) : 72;
    unsigned block = argc >= 5 ? parameter(argv[4], 96) : 40;
    if (cutoff < 3) return 2;
    uint8_t elf[4096];
    XFix fixes[256];
    code = x_elf_begin(elf, sizeof elf, fixes, 256);
    program(sha || portable, filter, cutoff, block, portable);
    if (!x_elf_finish(&code)) {
        fprintf(stderr, "encoding error %d at %u\n", code.error, code.n);
        return 1;
    }
    return fwrite(elf, 1, code.n, stdout) != code.n;
}
