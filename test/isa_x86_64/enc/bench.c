#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "simd.h"

enum { GROUPS = 65536, REPS = 40, SAMPLES = 7 };
static uint8_t data[GROUPS * 64];
static double now(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) exit(1);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}
/* Materialize ten mixed instructions per group, including SIB, disp8/32,
   immediate, REX, SSE2, VEX2/3, and a backward conditional branch. */
static uint32_t batch(unsigned seed) {
    XCode c = x_init(data, sizeof data, NULL, 0);
    for (unsigned i = 0; i < GROUPS; ++i) {
        XLabel top = {0};
        int r = (i + seed) & 15, s = (r + 7) & 15;
        x_bind(&c, &top);
        x_alu(&c, X_MOV, 64, r, xs(12, 10, 4, i * 8), 0);
        x_alu(&c, X_ADD, 64, r, xr(s), 0);
        x_imm(&c, X_XOR, 32, xr(s), i * 13);
        x_shift(&c, X_SHL, 64, xr(r), 3);
        x_alu(&c, X_MOV, 64, r, xm(13, -8), 1);
        x_vec(&c, XV_PXOR, 0, r, r, xr(s), 0);
        x_vec(&c, XV_ADDPS, 256, s, r, xr(3), 0);
        x_vec(&c, XV_VPMULLD, 256, r, s, xr(15), 0);
        x_imm(&c, X_CMP, 64, xr(s), 17);
        x_branch(&c, X_NE, &top, 1);
    }
    if (!x_link(&c)) exit(1);
    return c.n;
}
static uint64_t digest(uint32_t n) {
    uint64_t sum = 0;
    for (uint32_t i = 0; i < n; ++i) sum += data[i];
    return sum;
}
int main(void) {
    double rates[SAMPLES];
    uint32_t n = batch(0);
    uint64_t sum = digest(n);
    for (int trial = 0; trial < SAMPLES; ++trial) {
        uint64_t total = 0;
        double elapsed = 0;
        for (int i = 0; i < REPS; ++i) {
            double start = now();
            n = batch(i + trial);
            elapsed += now() - start;
            total += n;
            sum += digest(n); /* Observe every byte, outside the timed region. */
        }
        double rate = total / elapsed / 1e6;
        int i = trial;
        for (; i && rates[i - 1] > rate; --i) rates[i] = rates[i - 1];
        rates[i] = rate;
    }
    printf("encode_mb_s=%.2f (median of %d, %d instructions/sample, checksum=%llu)\n",
           rates[SAMPLES / 2], SAMPLES, REPS * GROUPS * 10, (unsigned long long)sum);
}
