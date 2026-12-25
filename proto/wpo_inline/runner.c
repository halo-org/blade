#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "native.h"
#include "build.tmp/p0.inc"
#include "build.tmp/p1.inc"
#include "build.tmp/p2.inc"
#include "build.tmp/p3.inc"
#include "build.tmp/p4.inc"
#include "build.tmp/p5.inc"

static const Kernel *const variants[] = {kernels0,kernels1,kernels2,kernels3,kernels4,kernels5};
enum { MODES=6, CASES=1024, N=8192, TRIALS=7, RUNS=96 };
static unsigned char data[3][N];
static U rng(void) {
    static U x = 731;
    x ^= x << 13; x ^= x >> 7; x ^= x << 17;
    return x;
}
static void fill(void) {
    for (int i = 0; i < N; ++i) {
        data[0][i] = 46 + rng()%14;
        data[1][i] = rng();
        data[2][i] = rng();
    }
}
static U reference(int k, U n, U acc) {
    const unsigned char *p = data[k];
    if (k == 0) {
        for (U i = 0; i+1 < n; i += 2) {
            unsigned a = p[i]-'0', b = p[i+1]-'0';
            acc = acc*33 + (a < 10 && b < 10 ? 10*a+b+1 : 0);
        }
    } else if (k == 1) {
        for (U i = 0; i < n; ++i) acc += p[i]*p[i]+i;
    } else {
        U pos = 0;
        for (U i = 0; i < n; ++i) {
            U bytes = 8*(p[i]/8+1);
            int fits = pos+bytes <= 4096;
            pos = (fits ? pos : 0) + bytes;
            acc += pos ^ fits;
        }
    }
    return acc;
}
static void differential(void) {
    unsigned checks = 0;
    for (int i = 0; i < CASES; ++i) {
        if (!(i%32)) fill();
        U seed = i ? rng() : ~0UL;
        U n = i < 4 ? (U)i : i == 4 ? N : rng()%(N+1);
        for (int k = 0; k < 3; ++k) {
            U expected = reference(k,n,seed);
            for (int m = 0; m < MODES; ++m) {
                U actual = variants[m][k]((U)data[k],n,seed);
                if (actual != expected) {
                    fprintf(stderr,"p%d kernel=%d n=%lu: %lu != %lu\n",m,k,n,actual,expected);
                    exit(1);
                }
                ++checks;
            }
        }
    }
    printf("equiv_tests_passed=%u (%u per policy)\n",checks,checks/MODES);
}
static double ms(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC,&t)) abort();
    return t.tv_sec*1000.0+t.tv_nsec*1e-6;
}
static volatile U sink;
static double sample(int mode, int k) {
    U x = 12345;
    Kernel fn = variants[mode][k];
    double start = ms();
    for (int j = 0; j < RUNS; ++j) x = fn((U)data[k],N,x);
    double elapsed = ms()-start;
    sink = x;
    return elapsed;
}
static void bench(char **sizes) {
    double times[MODES][3][TRIALS];
    fill();
    for (int r = 0; r < TRIALS; ++r) {
        for (int i = 0; i < MODES; ++i) {
            int mode = (i+r)%MODES;
            for (int k = 0; k < 3; ++k) {
                double x = sample(mode,k), *a = times[mode][k];
                int j = r;
                while (j && x < a[j-1]) { a[j] = a[j-1]; --j; }
                a[j] = x;
            }
        }
    }
    int best = 0;
    double total[MODES] = {0};
    double baseline = atof(sizes[0]);
    for (int m = 0; m < MODES; ++m) {
        double ratio = atof(sizes[m])/baseline;
        printf("p%d elf=%s ratio=%.6f ms(parse,slice,pool)=",m,sizes[m],ratio);
        for (int k = 0; k < 3; ++k) {
            double t = times[m][k][TRIALS/2];
            total[m] += t;
            printf(" %.4f",t);
        }
        printf(" speedup=%.6f\n",total[0]/total[m]);
        /* Advance only on a runtime win within the final 5% ELF cap. */
        if (ratio <= 1.05 && total[m] < total[best]) best = m;
    }
    printf("winner=p%d runtime_speedup_x=%.6f binary_size_ratio=%.6f\n",
           best,total[0]/total[best],atof(sizes[best])/baseline);
}
int main(int argc, char **argv) {
    differential();
    if (argc == MODES+1) bench(argv+1);
    else if (argc != 1) return 2;
    return 0;
}
