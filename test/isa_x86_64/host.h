#ifndef BLADE_HOST_H
#define BLADE_HOST_H
#include <cpuid.h>

typedef struct {
    int avx, avx2, fma, bmi, bmi2, lzcnt, popcnt, sha;
} Features;

/* BMI2 uses a VEX encoding but does not touch vector state. AVX and FMA
   additionally require OS support for saving XMM and YMM state. */
static inline Features host_features(void)
{
    Features f = {0};
    unsigned a, b, c, d;
    if (__get_cpuid(1, &a, &b, &c, &d)) {
        f.popcnt = (c >> 23) & 1;
        if (((c >> 27) & 3) == 3) {
            unsigned lo, hi;
            __asm__ volatile ("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0));
            f.avx = (lo & 6) == 6;
            f.fma = f.avx && ((c >> 12) & 1);
        }
    }
    if (__get_cpuid_count(7, 0, &a, &b, &c, &d)) {
        f.bmi = (b >> 3) & 1;
        f.bmi2 = (b >> 8) & 1;
        f.avx2 = f.avx && ((b >> 5) & 1);
        f.sha = (b >> 29) & 1;
    }
    if (__get_cpuid(0x80000001, &a, &b, &c, &d)) f.lzcnt = (c >> 5) & 1;
    return f;
}
#endif
