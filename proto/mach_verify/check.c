#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "decode.h"

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "%s:%d: %s\n", file, __LINE__, #test); exit(1); } } while (0)
#define COUNT(a) (sizeof(a) / sizeof *(a))
static unsigned char image[128 * 1024];
static const char *file;
static const Region secret = {0x600000, 0x600008};
static const Policy inputs = {.secret = 1 << DI, .regions = &secret, .count = 1};
static size_t read_fixture(const char *name) {
    file = name;
    FILE *f = fopen(name, "rb");
    CHECK(f);
    size_t n = fread(image, 1, sizeof image, f);
    CHECK(n && n < sizeof image && feof(f) && !ferror(f) && !fclose(f));
    return n;
}
static unsigned native(void) {
    pid_t pid = fork();
    CHECK(pid >= 0);
    if (!pid) { alarm(2); execl(file, file, (char *)0); _exit(255); }
    int status = 0;
    CHECK(waitpid(pid, &status, 0) == pid && WIFEXITED(status));
    return WEXITSTATUS(status);
}
static void fixtures(void) {
    static const struct { const char *name; enum Failure error; enum Leak leak; unsigned peak; } cases[] = {
        {"FRAME.elf", VALID, PUBLIC, 176}, {"NESTED.elf", VALID, PUBLIC, 96},
        {"PATHS.elf", VALID, PUBLIC, 48}, {"CLEAR.elf", VALID, PUBLIC, 16},
        {"PUBLIC_MEM.elf", VALID, PUBLIC, 8}, {"PUBLIC_INDIRECT.elf", VALID, PUBLIC, 16},
        {"PUBLIC_DIV.elf", VALID, PUBLIC, 8}, {"DATA_FLOW.elf", VALID, PUBLIC, 8},
        {"SELECT_SAFE.elf", VALID, PUBLIC, 8}, {"BENCH.elf", VALID, PUBLIC, 24},
        {"SECRET_MEM.elf", VALID, SECRET_BRANCH, 8}, {"OVERLAP.elf", VALID, SECRET_BRANCH, 8},
        {"SPILL.elf", VALID, SECRET_BRANCH, 24}, {"CROSS_CALL.elf", VALID, SECRET_BRANCH, 16},
        {"ADDRESS.elf", VALID, SECRET_ADDRESS, 8}, {"BASE_ADDRESS.elf", VALID, SECRET_ADDRESS, 8},
        {"INDIRECT_CALL.elf", UNKNOWN_TARGET, SECRET_INDIRECT, 16},
        {"INDIRECT_JMP.elf", UNKNOWN_TARGET, SECRET_INDIRECT, 8},
        {"DIVISOR.elf", VALID, SECRET_DIV, 8}, {"DIVIDEND.elf", VALID, SECRET_DIV, 8},
        {"CARRY.elf", VALID, SECRET_BRANCH, 8}, {"BRANCH_FAR.elf", VALID, SECRET_BRANCH, 8},
        {"SELECT_BRANCH.elf", VALID, SECRET_BRANCH, 8},
        {"DYNAMIC.elf", DYNAMIC_STACK, PUBLIC, 0}, {"CYCLE.elf", RECURSION, PUBLIC, 0},
        {"MUTUAL.elf", RECURSION, PUBLIC, 0}, {"INVALID_POP.elf", UNBALANCED, PUBLIC, 0},
        {"UNBALANCED_PATH.elf", UNBALANCED, PUBLIC, 0}, {"RETURN_WRITE.elf", BAD_STORE, PUBLIC, 0},
        {"LOOP.elf", BACK_EDGE, PUBLIC, 0}, {"UNMODELED.elf", UNSUPPORTED, PUBLIC, 0},
        {"INEXACT_PATH.elf", INEXACT, PUBLIC, 0}
    };
    unsigned leaks = 0, caught = 0, bounds = 0, exact = 0, executed = 0;
    for (size_t i = 0; i < COUNT(cases); ++i) {
        size_t n = read_fixture(cases[i].name);
        Proof p = verify_elf(image, n, &inputs);
        if (p.error != cases[i].error || p.leak != cases[i].leak || (p.error == VALID && p.peak != cases[i].peak)) {
            fprintf(stderr, "%s: error=%d at %#lx, leak=%d at %#lx, peak=%u\n", file, p.error,
                    (unsigned long)p.error_pc, p.leak, (unsigned long)p.leak_pc, p.peak);
            exit(1);
        }
        CHECK(certified(p) == (cases[i].error == VALID && !cases[i].leak));
        if (cases[i].leak) {
            ++leaks;
            caught += p.leak == cases[i].leak && p.leak_pc != 0;
            Policy unmarked = {0};
            CHECK(verify_elf(image, n, &unmarked).leak == PUBLIC);
        }
        if (cases[i].peak) {
            unsigned high = native();
            ++executed;
            CHECK(high == cases[i].peak);
            if (p.error == VALID) { ++bounds; exact += high == p.peak; }
        }
        if (!strcmp(file, "SELECT_BRANCH.elf"))
            printf("GCC select: conditional branch at %#lx on secret input\n", (unsigned long)p.leak_pc);
        if (!strcmp(file, "PATHS.elf")) CHECK(p.paths == 2);
    }
    printf("binaries_verified=%zu executed=%u leaks_caught_pct=%.2f (%u/%u) stack_bound_exact_pct=%.2f (%u/%u)\n",
           COUNT(cases), executed, 100.0 * caught / leaks, caught, leaks, 100.0 * exact / bounds, exact, bounds);
    CHECK(caught == leaks && exact == bounds);
}
static void negative_tests(void) {
    size_t n = read_fixture("NESTED.elf");
    for (size_t i = 0; i < 4096; ++i) CHECK(verify_elf(image, i, &inputs).error == BAD_ELF);
    CHECK(verify_elf(NULL, n, &inputs).error == BAD_ELF);
    CHECK(verify_elf(image, n, NULL).error == BAD_POLICY);
    Policy conflict = inputs;
    conflict.known = conflict.secret;
    CHECK(verify_elf(image, n, &conflict).error == BAD_POLICY);
    image[4] = 1;
    CHECK(verify_elf(image, n, &inputs).error == BAD_ELF);
    image[4] = 2;
    memset(image + 24, 0xff, 8);
    CHECK(verify_elf(image, n, &inputs).error == OUTSIDE_TEXT);
    memset(image + 32, 0xff, 8);
    CHECK(verify_elf(image, n, &inputs).error == BAD_ELF);
    n = read_fixture("SELECT_SAFE.elf");
    /* The generated static fixtures use one RX segment at file offset 4096. */
    unsigned char *code = image + 4096;
    CHECK(code[0] == 0x49);
    code[0] = 0xc3;
    CHECK(verify_elf(image, n, &inputs).peak == 0);
    memset(code, 0x50, 1024);
    CHECK(verify_elf(image, n, &inputs).error == OUTSIDE_TEXT);
    n = read_fixture("BENCH.elf");
    memset(code, 0x50, 1024);
    CHECK(verify_elf(image, n, &inputs).error == LIMIT);
    n = read_fixture("NESTED.elf");
    static const unsigned char wide[] = {0x4b, 0x8b, 0x84, 0xac, 0x80, 0, 0, 0};
    for (size_t i = 0; i < sizeof wide; ++i) CHECK(decode(wide, i).op == BAD);
    Ins m = decode(wide, sizeof wide);
    CHECK(m.op == MOV && m.s.base == R12 && m.s.index == R13 && m.s.scale == 4 && m.s.val == 128);
    CHECK(verify_elf(image, n, &inputs).error == VALID);
    puts("ELF bounds, policy validation, budget and truncated decode rejection: passed");
}
static double now(void) {
    struct timespec t;
    CHECK(!clock_gettime(CLOCK_MONOTONIC, &t));
    return t.tv_sec + t.tv_nsec / 1e9;
}
static void benchmark(void) {
    size_t n = read_fixture("BENCH.elf");
    size_t ph = le(image + 32, 8), rx = 0;
    CHECK(ph + le(image + 56, 2) * 56 <= n);
    for (unsigned i = 0; i < le(image + 56, 2); ++i) {
        unsigned char *h = image + ph + i * 56;
        if (le(h, 4) == 1 && (le(h + 4, 4) & 1)) rx += le(h + 32, 8);
    }
    CHECK(rx);
    enum { RUNS = 300, TRIALS = 7 };
    double rates[TRIALS];
    Proof p = verify_elf(image, n, &inputs);
    CHECK(!p.error && !p.leak && p.peak == 24);
    for (int trial = 0; trial < TRIALS; ++trial) {
        double start = now();
        for (int i = 0; i < RUNS; ++i) {
            Proof q = verify_elf(image, n, &inputs);
            CHECK(!q.error && !q.leak && q.peak == p.peak && q.instructions == p.instructions);
        }
        double us = (now() - start) * 1e6 * 1024 / (RUNS * rx);
        int i = trial;
        for (; i && rates[i - 1] > us; --i) rates[i] = rates[i - 1];
        rates[i] = us;
    }
    printf("check_us_per_kb=%.4f (1024 code bytes; %zu RX bytes, %u insns, median of %d x %d)\n",
           rates[TRIALS / 2], rx, p.instructions, TRIALS, RUNS);
}
int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "bench")) benchmark();
    else { fixtures(); negative_tests(); }
}
