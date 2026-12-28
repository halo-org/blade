#ifndef BLADE_REF_C_TIMER_H
#define BLADE_REF_C_TIMER_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static inline uint64_t now_ns(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) {
        perror("clock_gettime");
        exit(1);
    }
    return (uint64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

static inline double median_ms(uint64_t samples[], int n) {
    for (int i = 1; i < n; ++i) {
        uint64_t v = samples[i];
        int j = i;
        while (j && samples[j - 1] > v) {
            samples[j] = samples[j - 1];
            --j;
        }
        samples[j] = v;
    }
    if (!samples[0] || samples[n - 1] > INT64_MAX) {
        fprintf(stderr, "invalid timer interval\n");
        exit(1);
    }
    return samples[n / 2] / 1e6;
}

#endif
