#define _GNU_SOURCE
#include "loop.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>

#define REQUIRE(x) do { if (!(x)) { \
    fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #x); exit(1); \
} } while (0)

enum { SPACE = 16384, PAGE = 4096, TRIALS = 9, REPEATS = 32768 };
// Each test allocates two separate mmap regions and passes slices of n
// elements or more. The source loop induction variable has type u32.
static const Contract signature = {{1, false, 0}, {2, true, 0}, 32, SPACE};
static const float factor = 1.25f;

static Plan checked_plan(unsigned k, bool avx) {
    const Loop *loop = &loops[k];
    Plan p;
    Facts proved = verify(signature);
    Contract bad = signature;
    bad.x.min_len_minus_n = -1;
    REQUIRE(optimize(loop, verify(bad), avx, &p) == NEED_BOUNDS);
    bad = signature;
    bad.y.min_len_minus_n = -1;
    REQUIRE(optimize(loop, verify(bad), avx, &p) == (k == SUM ? OK : NEED_BOUNDS));
    enum Result shared = k == SUM || k == ROW_DOT ? OK : NEED_EXCLUSIVE;
    bad = signature;
    bad.y.unique = false;
    REQUIRE(optimize(loop, verify(bad), avx, &p) == shared);
    bad = signature;
    bad.y.region = bad.x.region;
    REQUIRE(optimize(loop, verify(bad), avx, &p) == shared);
    bad = signature;
    bad.max_n = UINT64_MAX;
    REQUIRE(optimize(loop, verify(bad), avx, &p) == NEED_NOWRAP);
    if (k != CLAMP) {
        bad.iv_bits = 64;
        REQUIRE(optimize(loop, verify(bad), avx, &p) == NEED_NOWRAP);
    }
    Loop malformed = *loop;
    malformed.body[0] = CHECK_Y;
    REQUIRE(optimize(&malformed, proved, avx, &p) == INVALID_IR);
    REQUIRE(optimize(loop, proved, avx, &p) == OK);
    REQUIRE(p.checks == (k == SAXPY ? 3u : k == SUM ? 1u : 2u));
    REQUIRE(p.eliminated == p.checks);
    for (size_t i = 0; i < sizeof p.ops / sizeof p.ops[0]; ++i)
        REQUIRE(p.ops[i] != CHECK_X && p.ops[i] != CHECK_Y);
    return p;
}

// End both arrays at inaccessible guard pages, including the n=0 case.
static uint8_t *buffer(void) {
    void *base = mmap(NULL, SPACE + PAGE, PROT_READ | PROT_WRITE,
                      MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    REQUIRE(base != MAP_FAILED);
    uint8_t *end = (uint8_t *)base + SPACE;
    REQUIRE(mprotect(end, PAGE, PROT_NONE) == 0);
    return end;
}

static void fill(uint8_t *end, enum Element type, uint32_t seed) {
    uint8_t *buf = end - SPACE;
    for (unsigned i = 0; i < SPACE; ++i) {
        seed = seed * 1664525u + 1013904223u;
        buf[i] = seed >> 24;
    }
    if (type == F32) {
        // Dyadic inputs make individual products exact even if GCC fuses FMA.
        for (unsigned i = 0; i < SPACE / 4; ++i)
            ((float *)buf)[i] = ((int)(buf[4*i] & 127) - 64) * 0.125f;
    } else if (type == I16) {
        // Cover the pmaddwd signed-pair overflow case, reduced modulo 2^32.
        for (int i = 1; i <= 64; ++i) ((int16_t *)end)[-i] = INT16_MIN;
    }
}

static void differential(unsigned k, const Plan *p, KernelFn generated) {
    uint8_t *x = buffer(), *y = buffer(), *ref = buffer();
    fill(x, p->type, 42);
    REQUIRE(mprotect(x-SPACE, SPACE, PROT_READ) == 0);
    const size_t last = SPACE >> p->shift;
    for (size_t sample = 0; sample <= 516; ++sample) {
        size_t n = sample <= 513 ? sample : last - (516 - sample);
        size_t bytes = n << p->shift;
        fill(ref, p->type, 7);
        memcpy(y-SPACE, ref-SPACE, SPACE);
        uint32_t want = plain[k](ref-bytes, x-bytes, n, factor);
        uint32_t got = generated(y-bytes, x-bytes, n, factor);
        if (want != got || memcmp(ref-SPACE, y-SPACE, SPACE)) {
            fprintf(stderr, "%s vec=%u n=%zu: plain=%u generated=%u\n",
                    loops[k].name, p->vector_bytes, n, want, got);
            exit(1);
        }
        fill(y, p->type, 7);
        REQUIRE(native[k](y-bytes, x-bytes, n, factor) == want);
        REQUIRE(memcmp(ref-SPACE, y-SPACE, SPACE) == 0);
    }
    REQUIRE(munmap(x-SPACE, SPACE+PAGE) == 0);
    REQUIRE(munmap(y-SPACE, SPACE+PAGE) == 0);
    REQUIRE(munmap(ref-SPACE, SPACE+PAGE) == 0);
}

static uint64_t now(void) {
    struct timespec t;
    REQUIRE(clock_gettime(CLOCK_MONOTONIC_RAW, &t) == 0);
    return (uint64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

static int cmp_time(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static void benchmark(unsigned k, const Plan *p, KernelFn generated) {
    KernelFn variants[] = {plain[k], native[k], generated};
    uint8_t *x = buffer(), *y = buffer(), *ref = buffer();
    fill(x, p->type, 42);
    REQUIRE(mprotect(x-SPACE, SPACE, PROT_READ) == 0);
    const unsigned rows = k == ROW_DOT ? 16 : 1;
    const size_t pitch = SPACE / rows, n = pitch >> p->shift;
    uint32_t reference = 0;
    uint64_t samples[3][TRIALS];
    for (unsigned trial = 0; trial < TRIALS; ++trial) {
        for (unsigned order = 0; order < 3; ++order) {
            unsigned v = (trial + order) % 3;
            KernelFn fn = variants[v];
            fill(y, p->type, 7);
            uint32_t digest = 0;
            uint64_t start = now();
            for (unsigned r = 0; r < REPEATS; ++r)
                for (unsigned row = 0; row < rows; ++row)
                    digest += fn(y-SPACE, x-SPACE + row*pitch, n, factor);
            samples[v][trial] = now() - start;
            if (!trial && !v) {
                reference = digest;
                memcpy(ref-SPACE, y-SPACE, SPACE);
            }
            REQUIRE(digest == reference && memcmp(ref-SPACE, y-SPACE, SPACE) == 0);
        }
    }
    double ms[3];
    for (unsigned v = 0; v < 3; ++v) {
        qsort(samples[v], TRIALS, sizeof(uint64_t), cmp_time);
        ms[v] = samples[v][TRIALS/2] / 1e6;
    }
    printf("%s %.6f %.6f %.6f %.6f %.1f\n", loops[k].name, ms[2], ms[0], ms[1],
           ms[0]/ms[2], 100.0 * p->eliminated / p->checks);
    REQUIRE(munmap(x-SPACE, SPACE+PAGE) == 0);
    REQUIRE(munmap(y-SPACE, SPACE+PAGE) == 0);
    REQUIRE(munmap(ref-SPACE, SPACE+PAGE) == 0);
}

int main(int argc, char **argv) {
    bool bench = argc == 2 && !strcmp(argv[1], "bench");
    bool avx = __builtin_cpu_supports("avx2");
    if (bench) {
        printf("%s %u bytes x %u reps, median of %u rotating trials\n",
               avx ? "AVX2" : "SSE2", SPACE, REPEATS, TRIALS);
        puts("kernel blade_opt_ms gcc_o3_plain_ms gcc_o3_restrict_ms speedup_vs_gcc_plain checks_eliminated_pct");
    }
    for (unsigned k = 0; k < KERNELS; ++k) {
        for (unsigned target = 0; target <= avx; ++target) {
            Plan p = checked_plan(k, target);
            Code code = lower(&p);
            differential(k, &p, code.run);
            if (bench && target == avx) benchmark(k, &p, code.run);
            destroy(code);
        }
    }
    puts(avx ? "PASS: SSE2 + AVX2, proof gates, lengths 0..513 and full-buffer edges vs both GCC variants"
             : "PASS: SSE2, proof gates, lengths 0..513 and full-buffer edges vs both GCC variants");
}
