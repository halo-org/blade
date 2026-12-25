#ifndef BLADE_REF_C_BENCH_H
#define BLADE_REF_C_BENCH_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Each executable links exactly one workload. Only run() is timed. */
extern const struct workload {
    uint64_t items;
    const char *unit;
    uint64_t expected;
} workload;

void prepare(void);   /* Restore inputs before each sample. */
void run(void);
uint64_t checksum(void);

static inline void check(int ok, const char *message) {
    if (!ok) {
        fprintf(stderr, "%s\n", message);
        exit(1);
    }
}

/* SplitMix64, seeded separately by each workload. */
static inline uint64_t random64(uint64_t *state) {
    uint64_t z = (*state += UINT64_C(0x9e3779b97f4a7c15));
    z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
    return z ^ (z >> 31);
}

static inline uint64_t fold(uint64_t hash, uint64_t word) {
    return (hash ^ word) * UINT64_C(1099511628211);
}

#endif
