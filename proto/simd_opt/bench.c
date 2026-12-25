#include "kernels.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

enum { BYTES = 16384, PAIRS = BYTES / (2 * sizeof(float)), SAMPLES = 11 };
static _Alignas(64) uint8_t a[BYTES], b[BYTES];
static _Alignas(64) float x[PAIRS], y[PAIRS];
static _Alignas(64) uint32_t state[BYTES / 4];
static volatile size_t observed;
static volatile float sum;

enum Op {SCAN, COPY, FILL, DOT, CHACHA, COUNT};
static const char *names[] = {"scan", "copy", "fill", "dot", "chacha20"};

static uint64_t now(void) {
    struct timespec t;
    assert(clock_gettime(CLOCK_MONOTONIC_RAW, &t) == 0);
    return (uint64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

static uint64_t run(const Backend *k, enum Op op, unsigned reps) {
    for (unsigned i = 0; i < BYTES / 4; ++i) state[i] = 0x12345678u + i;
    uint64_t start = now();
    switch (op) {
        case SCAN:
            for (unsigned i = 0; i < reps; ++i) observed = k->scan(a, BYTES, 255);
            break;
        case COPY:
            for (unsigned i = 0; i < reps; ++i) k->copy(b, a, BYTES);
            break;
        case FILL:
            for (unsigned i = 0; i < reps; ++i) k->fill(b, BYTES, (uint8_t)i);
            break;
        case DOT:
            for (unsigned i = 0; i < reps; ++i) sum = k->dot(x, y, PAIRS);
            break;
        case CHACHA:
            for (unsigned i = 0; i < reps; ++i) k->block(state, BYTES / 64);
            break;
        default: abort();
    }
    return now() - start;
}

static int compare(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static void measure(const Backend *k, enum Op op) {
    Backend gcc = {"gcc", gcc_scan, gcc_copy, gcc_fill, k->reference_dot, NULL, gcc_chacha20};
    const Backend *programs[] = {k, &gcc};
    unsigned reps[2] = {1, 1};
    double rate[2][SAMPLES];
    for (int j = 0; j < 2; j++)
        while (run(programs[j], op, reps[j]) < 2500000) reps[j] *= 2;
    for (int sample = 0; sample < SAMPLES; sample++) {
        for (int turn = 0; turn < 2; turn++) {
            int j = turn ^ (sample & 1);
            uint64_t ns = run(programs[j], op, reps[j]);
            // One dot op is one pair, not two FLOPs. Byte kernels count
            // payload once, not both read and write traffic.
            rate[j][sample] = (double)reps[j] * (op == DOT ? PAIRS * 1000 : BYTES) / ns;
        }
    }
    for (int j = 0; j < 2; j++) qsort(rate[j], SAMPLES, sizeof(double), compare);
    double blade = rate[0][SAMPLES/2], base = rate[1][SAMPLES/2];
    printf("%s,%s,%s,%.6f,%.6f,%.6f\n", k->name, names[op],
           op == DOT ? "Mpair/s" : "GB/s", blade, base, blade / base);
}

int main(void) {
    for (unsigned i = 0; i < BYTES; ++i) a[i] = i % 255;
    for (unsigned i = 0; i < PAIRS; ++i) {
        x[i] = i * 0x1p-11f;
        y[i] = (i ^ 1777u) * 0x1p-12f;
    }
    puts("isa,kernel,unit,blade,gcc,speedup");
    for (size_t i = 0; i < sizeof backends / sizeof *backends; i++)
        for (enum Op op = SCAN; op < COUNT; ++op) measure(&backends[i], op);
}
