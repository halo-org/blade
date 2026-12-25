#define _POSIX_C_SOURCE 200809L
#include "kernels.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

/* Nine interleaved samples per tier. Each compile sample includes the
 * entire W^X lifecycle. Inputs, validation and resets are not timed. */
enum { SAMPLES = 9, COMPILES = 100, N = 1<<20, SORT_N = 1<<16 };
static Word a[N], b[N], sort_input[SORT_N], gold[SORT_N];
static uint32_t data[N];
static uint8_t bytes[N];
static volatile Word sink;

static Word nanos(void) {
    struct timespec ts;
    int rc = clock_gettime(CLOCK_MONOTONIC,&ts);
    assert(rc == 0);
    return (Word)ts.tv_sec * 1000000000 + ts.tv_nsec;
}
static double median(double *v) {
    for (int i = 1; i < SAMPLES; ++i) {
        double x = v[i];
        int j = i;
        while (j && x < v[j-1]) { v[j] = v[j-1]; --j; }
        v[j] = x;
    }
    return v[SAMPLES/2];
}
static double compile_us(const Module *m, Tier tier) {
    Word start = nanos();
    for (int j = 0; j < COMPILES; ++j) {
        Image img;
        int rc = compile(m,tier,&img);
        assert(!rc);
        dispose(&img);
    }
    return (nanos()-start) / (1000.0*COMPILES);
}
static double runtime_ms(enum Kernel k, Entry fn, Word expected) {
    static const struct { Word x,y,z; int reps; } runs[] = {
        [QUICKSORT] = {(Word)a,0,SORT_N,1},
        [FIB] = {8*N,0,0,1},
        [DOT] = {(Word)a,(Word)b,N,8},
        [SCAN] = {(Word)bytes,N,255,8},
        [MIX] = {(Word)data,N,0x12345678,3},
    };
    if (k == QUICKSORT) memcpy(a,sort_input,sizeof sort_input);
    Word total = 0, start = nanos();
    for (int j = 0; j < runs[k].reps; ++j)
        total += fn(runs[k].x,runs[k].y,runs[k].z);
    Word elapsed = nanos()-start;
    sink = total;
    if (k == QUICKSORT) assert(!memcmp(a,gold,sizeof gold));
    if (fn != reference[k]) assert(total == expected);
    return elapsed / 1e6;
}

static void run(enum Kernel k) {
    Module m;
    kernel(&m,k);
    int ops = 0;
    for (int i = 0; i < m.n; ++i) ops += m.fn[i].n;
    Image dev, rel;
    int ok = compile(&m,DEV,&dev);
    assert(!ok);
    ok = compile(&m,RELEASE,&rel);
    assert(!ok);
    Entry modes[] = {dev.run, rel.run, reference[k]};
    double c[2][SAMPLES], r[3][SAMPLES];
    runtime_ms(k,reference[k],0);
    Word expected = sink;
    runtime_ms(k,dev.run,expected);
    runtime_ms(k,rel.run,expected);
    for (int i = 0; i < SAMPLES; ++i) {
        for (int j = 0; j < 2; ++j) {
            int t = (j+i)%2;
            c[t][i] = compile_us(&m,t);
        }
        for (int j = 0; j < 3; ++j) {
            int t = (j+i)%3;
            r[t][i] = runtime_ms(k,modes[t],expected);
        }
    }
    double dev_us = median(c[0]), rel_us = median(c[1]);
    double d = median(r[0]), o = median(r[1]), gcc = median(r[2]);
    printf("%s,%d,%.5f,%.5f,%.0f,%.6f,%.6f,%.6f,%.6f,%zu,%zu\n",
           names[k],ops,dev_us,rel_us,1e6*ops/dev_us,d,o,gcc,o/gcc,dev.bytes,rel.bytes);
    dispose(&dev);
    dispose(&rel);
}

int main(void) {
    Word seed = 37;
    for (int i = 0; i < N; ++i) {
        seed ^= seed << 13;
        seed ^= seed >> 7;
        seed ^= seed << 17;
        a[i] = seed;
        b[i] = seed ^ (seed>>15);
        data[i] = seed;
        bytes[i] = seed % 255;
        if (i < SORT_N) sort_input[i] = seed;
    }
    bytes[N-1] = 255;
    memcpy(gold,sort_input,sizeof gold);
    reference[QUICKSORT]((Word)gold,0,SORT_N);
    puts("kernel,mir_ops,dev_compile_us,rel_compile_us,dev_mir_ops_s,dev_runtime_ms,"
         "rel_runtime_ms,gcc_o3_runtime_ms,rel_vs_gcc_ratio,dev_bytes,rel_bytes");
    for (int k = 0; k < KERNELS; ++k) run(k);
}
