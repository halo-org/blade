#define _POSIX_C_SOURCE 200809L
#include "fixtures.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static K3Arena scratch;
static uint8_t vc[COUNT(examples)][2048];
static size_t lengths[COUNT(examples)];
static K3Goal decoded;

static double now(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) exit(1);
    return (double)t.tv_sec + 1e-9 * t.tv_nsec;
}

static size_t batch(void) {
    size_t steps = 0;
    for (size_t i = 0; i < COUNT(examples); ++i) {
        const Fixture *f = &examples[i];
        if (!k3_decode(&decoded, vc[i], lengths[i])) exit(1);
        size_t n = k3_check(&decoded, f->proof, f->size, &scratch);
        if (!n) {
            fprintf(stderr, "rejected %s\n", f->name);
            exit(1);
        }
        steps += n;
    }
    return steps;
}

int main(void) {
    double times[21];
    size_t bytes = 0, statements = 0;
    for (size_t i = 0; i < COUNT(examples); ++i) {
        lengths[i] = encode(examples[i].goal, vc[i]);
        statements += lengths[i];
        bytes += examples[i].size;
    }
    size_t steps = batch();
    if (steps != 50) return 1;
    for (size_t i = 0; i < COUNT(times); ++i) {
        size_t total = 0;
        double t = now();
        for (int j = 0; j < 2000; ++j) total += batch();
        t = now() - t;
        if (total != 100000 || t <= 0) return 1;
        size_t j = i;
        while (j && t < times[j-1]) {
            times[j] = times[j-1];
            --j;
        }
        times[j] = t;
    }
    double median = times[COUNT(times)/2];
    printf("proofs=%zu bytes=%zu avg_proof_bytes=%.6f steps=%zu arena_bytes=%zu goal_bytes=%zu\n",
           COUNT(examples), bytes, (double)bytes/COUNT(examples), steps,
           sizeof scratch, sizeof(K3Goal));
    printf("statement_bytes=%zu avg_certificate_bytes=%.6f\n",
           statements, (double)(bytes+statements)/COUNT(examples));
    printf("median_100k_ms=%.6f check_steps_per_sec=%.0f\n", median*1e3, 100000/median);
    return 0;
}
